#include "backend.h"
#include <QRegularExpression>
#include <QSet>

const QStringList Backend::conditionals{"IF", "THEN", "ELSE", "END"};
const QStringList Backend::comparisons{"==", "≠", "≤", "≥", "<", ">", "!=", "<=", ">="};
const QStringList Backend::operations = QString(
    "+ - * / ^ % mod root sqrt square inv sign fact convert ubase toq toqpi eval pi euler tau phi random "
    "ln log logx exp ten deg rad sin cos tan asin acos atan "
    "sinh cosh tanh asinh acosh atanh "
    "enter swap over drop pick roll lastx lastarg result clear undo redo "
    "stoA stoB stoC stoD stoE stoF A B C D E F "
    "bin oct dec hex stws rcws r2b b2r and or xor not nand nor "
    "shl shr asr rol ror maskl maskr bset bclr btst popcount tsec tmsc"
).split(' ') + comparisons;

const QStringList Backend::reports{"stack", "regs", "status", "vars"};
const QStringList Backend::variableActions{"sto", "rcl", "purg"};

QString Backend::variableName(QString token) {
    if (token.size() >= 2 && token.startsWith("'") && token.endsWith("'"))
        token = token.sliced(1, token.size() - 2);
    static const QStringList reserved{"help", "history", "results", "quit", "e"};
    if (conditionals.contains(token) || operations.contains(token) || Backend::statisticsKeys.contains(token) ||
        variableActions.contains(token) || reports.contains(token) || reserved.contains(token))
        return {};
    return token;
}

QString Backend::program(const QString &name) const {
    const auto it = state.variables.constFind(name);
    return it != state.variables.cend() && it->isProgram() ? it->text : QString();
}

Backend::Instruction Backend::instruction(const QStringList &tokens, int &i) const {
    const auto &token = tokens.at(i);
    if (token == "<<") {
        int end = i;
        int depth = 1;
        while (++end < tokens.size()) {
            if (tokens[end] == "<<") ++depth;
            if (tokens[end] == ">>" && --depth == 0) break;
        }
        if (end == tokens.size() || tokens.value(end + 2) != "sto") return {"program", {}};
        const auto source = tokens.mid(i, end - i + 1).join(' ');
        i = end + 2;
        return {"program", tokens[end + 1] + " " + source};
    }
    static const QRegularExpression index("^[+-]?[0-9]+$");
    if (tokens.value(i + 1) == "result" && !variableActions.contains(tokens.value(i + 2)) &&
        index.match(token).hasMatch()) {
        ++i;
        return {"result", token};
    }
    if (variableActions.contains(tokens.value(i + 1))) {
        ++i;
        return {tokens[i], variableName(token)};
    }
    if (operations.contains(token) || statisticsKeys.contains(token) || variableActions.contains(token))
        return {token, {}};
    if (!program(token).isEmpty()) return {"call", token};
    return {"paste", token};
}

bool Backend::validProgram(const QString &source) {
    if (!source.startsWith("<< ") || !source.endsWith(" >>") || source != source.simplified()) return false;
    const auto words = source.split(' ');
    if (words.size() < 3 || words.size() > instructionLimit + 2) return false;
    enum class Block { Local, Test, TrueBranch, FalseBranch };
    QList<Block> blocks;
    for (int i = 1; i < words.size() - 1; ++i) {
        const auto &word = words[i];
        if (word == "->") {
            QSet<QString> names;
            while (++i < words.size() && words[i] != "<<") {
                const auto &name = words[i];
                if (!validName(name) || variableName(name).isEmpty() || names.contains(name)) return false;
                names.insert(name);
            }
            blocks.append(Block::Local);
            if (names.isEmpty() || names.size() > 100 || i >= words.size() - 2 ||
                words[i + 1] == ">>" || blocks.size() > 32) return false;
        } else if (word == ">>") {
            if (blocks.isEmpty() || blocks.takeLast() != Block::Local) return false;
        } else if (word == "IF") {
            blocks.append(Block::Test);
            if (blocks.size() > 32) return false;
        } else if (word == "THEN") {
            if (blocks.isEmpty() || blocks.last() != Block::Test) return false;
            blocks.last() = Block::TrueBranch;
        } else if (word == "ELSE") {
            if (blocks.isEmpty() || blocks.last() != Block::TrueBranch) return false;
            blocks.last() = Block::FalseBranch;
        } else if (word == "END") {
            if (blocks.isEmpty() || blocks.last() == Block::Test || blocks.last() == Block::Local) return false;
            blocks.removeLast();
        } else if (word == "<<" || word == "undo" || word == "redo" ||
            word.startsWith(':') || reports.contains(word) || word == "quit" ||
            word == "history" || word == "help" || word == "results") return false;
    }
    return blocks.isEmpty();
}

QString Backend::runProgram(const QString &name, int depth, int &remaining) {
    // Copy the body before executing it. A program may change variables.
    const auto source = program(name);
    if (source.isEmpty()) return tr("Unknown variable");
    if (depth >= 32) return tr("Program limit exceeded");
    // Each invocation owns its local scopes. Called programs get their own list.
    QList<QMap<QString, Value>> scopes;
    const auto tokens = source.mid(3, source.size() - 6).split(' ');
    int skipping = 0;
    for (int i = 0; i < tokens.size(); ++i) {
        if (--remaining < 0) return tr("Program limit exceeded");
        const auto &token = tokens[i];
        // Skip the inactive branch without evaluating its tests or binding locals.
        if (skipping) {
            if (token == "IF") ++skipping;
            else if (token == "END") --skipping;
            else if (token == "ELSE" && skipping == 1) skipping = 0;
            continue;
        }
        if (token == "IF" || token == "END") continue;
        if (token == "THEN") {
            if (state.stack.isEmpty()) return tr("Need X value");
            const auto test = state.stack.takeLast();
            if (!test.real || test.isProgram() || !test.unit.isEmpty()) return tr("Invalid number");
            if (test.text == "0") skipping = 1;
            continue;
        }
        if (token == "ELSE") {
            skipping = 1;
            continue;
        }
        if (token == "->") {
            // validProgram checked the delimiters and names at definition or restore.
            const int open = tokens.indexOf("<<", i + 1);
            if (state.stack.size() < open - i - 1) return tr("Not enough arguments");
            QMap<QString, Value> locals;
            for (int j = open - 1; j > i; --j)
                locals.insert(tokens[j], state.stack.takeLast());
            scopes.append(std::move(locals));
            i = open;
            continue;
        }
        if (tokens[i] == ">>") {
            scopes.removeLast();
            continue;
        }
        const auto step = instruction(tokens, i);
        const bool named = variableActions.contains(step.action);
        const auto &localName = named ? step.payload : token;
        Value *local = nullptr;
        for (auto it = scopes.rbegin(); it != scopes.rend(); ++it) {
            auto found = it->find(localName);
            if (found != it->end()) {
                local = &found.value();
                break;
            }
        }
        if (local) {
            if (step.action == "purg") return tr("Cannot purge a local variable");
            if (step.action == "sto") {
                if (state.stack.isEmpty()) return tr("Need X value");
                *local = state.stack.takeLast();
            } else {
                if (state.stack.size() >= 100) return tr("Stack full");
                state.stack.append(*local);
            }
            continue;
        }
        // Only the outer execute() takes an undo snapshot and emits changed().
        const auto error = step.action == "call" ? runProgram(step.payload, depth + 1, remaining)
                                                : apply(step.action, step.payload);
        if (!error.isEmpty()) return error;
    }
    return {};
}
