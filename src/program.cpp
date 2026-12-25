#include "backend.h"
#include <QRegularExpression>

const QStringList Backend::operations = QString(
    "+ - * / ^ % mod root sqrt square inv sign fact convert ubase toq toqpi eval pi euler tau phi random "
    "ln log logx exp ten deg rad sin cos tan asin acos atan "
    "sinh cosh tanh asinh acosh atanh "
    "enter swap over drop pick roll lastx lastarg result clear undo redo "
    "stoA stoB stoC stoD stoE stoF A B C D E F "
    "bin oct dec hex stws rcws r2b b2r and or xor not nand nor "
    "shl shr asr rol ror maskl maskr bset bclr btst popcount tsec tmsc"
).split(' ');

const QStringList Backend::reports{"stack", "regs", "status", "vars"};
const QStringList Backend::variableActions{"sto", "rcl", "purg"};

QString Backend::variableName(QString token) {
    if (token.size() >= 2 && token.startsWith("'") && token.endsWith("'"))
        token = token.sliced(1, token.size() - 2);
    static const QStringList reserved{"help", "history", "results", "quit", "e"};
    if (operations.contains(token) || Backend::statisticsKeys.contains(token) ||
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
        const int end = tokens.indexOf(">>", i + 1);
        if (end < 0 || tokens.value(end + 2) != "sto") return {"program", {}};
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
    for (int i = 1; i < words.size() - 1; ++i) {
        const auto &word = words[i];
        if (word == "<<" || word == ">>" || word == "undo" || word == "redo" ||
            word.startsWith(':') || reports.contains(word) || word == "quit" ||
            word == "history" || word == "help" || word == "results") return false;
    }
    return true;
}

QString Backend::runProgram(const QString &name, int depth, int &remaining) {
    // Copy the body before executing it. A program may change variables.
    const auto source = program(name);
    if (source.isEmpty()) return tr("Unknown variable");
    if (depth >= 32) return tr("Program limit exceeded");
    const auto tokens = source.mid(3, source.size() - 6).split(' ');
    for (int i = 0; i < tokens.size(); ++i) {
        if (--remaining < 0) return tr("Program limit exceeded");
        const auto step = instruction(tokens, i);
        // Only the outer execute() takes an undo snapshot and emits changed().
        const auto error = step.action == "call" ? runProgram(step.payload, depth + 1, remaining)
                                                : apply(step.action, step.payload);
        if (!error.isEmpty()) return error;
    }
    return {};
}
