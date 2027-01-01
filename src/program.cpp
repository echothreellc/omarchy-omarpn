#include "backend.h"
#include <QScopeGuard>
#include <algorithm>
#include "decimal.h"
#include <QRegularExpression>
#include <QSet>

const QStringList Backend::controlWords{"if", "iferr", "case", "then", "else", "end", "for", "start", "next", "step", "while", "repeat", "do", "until"};
const QStringList Backend::comparisons{"same", "==", "≠", "≤", "≥", "<", ">", "!=", "<=", ">="};
const QStringList Backend::listCommands{
    "get", "put", "geti", "puti", "size", "pos", "→list", "->list", "list→", "list->"
};
const QStringList Backend::lineCommands{
    "row+", "row-", "col+", "col-", "rswp", "cswp", "rci", "rcij",
    "→row", "->row", "row→", "row->", "→col", "->col", "col→", "col->"
};
const QStringList Backend::operations = QString(
    "+ - * / ^ % mod root sqrt sq square r->c r→c c->r c→r re im conj inv neg sign abs dot cross det trace rank cond rref lu lq qr svl svd schur egv egvl lsq trn idn con rdm ranm sub repl arg polar rect fact convert ubase toq toqpi cllcd disp freeze input msgbox key wait →str str→ ->str str-> eval define pi euler tau phi rand random "
    "ln log logx exp ten deg rad grad sin cos tan asin acos atan "
    "sinh cosh tanh asinh acosh atanh "
    "dup enter swap over drop pick roll lastx lastarg result clear undo redo "
    "stoA stoB stoC stoD stoE stoF A B C D E F "
    "bin oct dec hex stws rcws r2b b2r and or xor not nand nor "
    "shl shr asr rol ror maskl maskr bset bclr btst popcount tsec tmsc"
).split(' ') + comparisons + listCommands + lineCommands;

const QStringList Backend::reports{"stack", "regs", "status", "vars"};
const QStringList Backend::variableActions{"sto", "rcl", "purg"};

QString Backend::variableName(QString token) {
    if (token.size() >= 2 && token.startsWith("'") && token.endsWith("'"))
        token = token.sliced(1, token.size() - 2);
    if (controlWords.contains(token) || operations.contains(token) || Backend::statisticsKeys.contains(token) ||
        variableActions.contains(token) || reports.contains(token) || token == "e")
        return {};
    return token;
}

QString Backend::program(const QString &name) const {
    const auto it = state.variables.constFind(name);
    return it != state.variables.cend() && (it->isProgram() || it->isEquation()) ? it->text : QString();
}

bool Backend::validString(const QString &text) {
    // Bound repeated doubling with ENTER + and keep terminal control codes out.
    static const QRegularExpression literal(R"(\A\x22(?:[^\x22\\\p{Cc}]|\\[\x22\\])*+\x22\z)");
    return text.size() <= 65536 && literal.match(text).hasMatch();
}

QStringList Backend::tokenize(const QString &line, bool groupLists, QList<SourceRange> *ranges) {
    if (ranges) ranges->clear();
    qsizetype start = 0;
    // Keep quoted expressions together, including spaces in a program body.
    static const QRegularExpression token(R"(\x22(?:[^\x22\\]|\\.)*+\x22(?=[\s{}]|$)|(?:fun)?'[^']*'(?=[\s{}]|$)|[{}]|[^\s{}]+)");
    QStringList words;
    auto matches = token.globalMatch(line);
    // Keep list contents opaque to program control flow and variable lookahead.
    int depth = 0;
    QStringList list;
    while (matches.hasNext()) {
        auto match = matches.next();
        if (!depth) start = match.capturedStart();
        auto word = match.captured();
        // Consume the entire literal before interpreting any names or commands.
        if (word.startsWith('[')) {
            const auto start = match.capturedStart();
            auto balance = word.count('[') - word.count(']');
            while (balance > 0 && matches.hasNext()) {
                match = matches.next();
                const auto part = match.capturedView();
                balance += part.count('[') - part.count(']');
            }
            word = line.mid(start, match.capturedEnd() - start);
        }
        if (groupLists && word == "{") ++depth;
        if (!depth) words.append(word);
        else {
            list.append(word);
            if (word == "}" && --depth == 0) {
                words.append(list.join(' '));
                list.clear();
            }
        }
        if (ranges && !depth) ranges->append({start, match.capturedEnd()});
    }
    if (depth) {
        words.append(list.join(' '));
        if (ranges) ranges->append({start, line.size()});
    }
    return words;
}

Backend::Instruction Backend::instruction(const QStringList &tokens, int &i) const {
    const auto &token = tokens.at(i);
    if (token == "<<" || token == "«") {
        int end = i;
        int depth = 1;
        while (++end < tokens.size()) {
            if (tokens[end] == "<<" || tokens[end] == "«") ++depth;
            if ((tokens[end] == ">>" || tokens[end] == "»") && --depth == 0) break;
        }
        if (end == tokens.size()) return {"program", {}};
        const auto source = tokens.mid(i, end - i + 1).join(' ');
        if (tokens.value(end + 2) != "sto") {
            i = end;
            return {"paste", source};
        }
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
    if (state.variables.contains(token)) return {"call", token};
    return {"paste", token};
}

bool Backend::validProgram(const QString &source, int *at) {
    if (!source.startsWith("<< ") || !source.endsWith(" >>")) return false;
    const auto words = tokenize(source);
    if (words.size() < 3 || words.size() > instructionLimit + 2 ||
        words.last() != ">>" || words.join(' ') != source) return false;
    enum class Block { Literal, Local, Test, TrueBranch, FalseBranch, FirstCaseTest, CaseTest, CaseBody, Counter, WhileTest, WhileBody, DoBody, DoTest };
    QList<Block> blocks;
    for (int i = 1; i < words.size() - 1; ++i) {
        if (at) *at = i;
        const auto &word = words[i];
        if (word.startsWith('"') && !validString(word)) return false;
        if (word.startsWith("fun'") && !validFunctional(word)) return false;
        if (word.startsWith('[')) {
            Value array;
            if (!parseArray(word, array)) return false;
        }
        if (word == "}" || (word.startsWith('{') && !word.endsWith('}'))) return false;
        if (word == "->") {
            QSet<QString> names;
            while (++i < words.size() && words[i] != "<<") {
                const auto &name = words[i];
                if (!validName(name) || variableName(name).isEmpty() || names.contains(name)) return false;
                names.insert(name);
            }
            blocks.append(Block::Local);
            if (names.isEmpty() || names.size() > 100 || i >= words.size() - 2 ||
                words[i + 1] == ">>") return false;
        } else if (word == "<<") {
            if (words[i + 1] == ">>") return false;
            blocks.append(Block::Literal);
        } else if (word == ">>") {
            if (blocks.isEmpty()) return false;
            const auto open = blocks.takeLast();
            if (open != Block::Local && open != Block::Literal) return false;
        } else if (word == "for" || word == "start") {
            if (word == "for") {
                const auto &counter = words[++i];
                if (!validName(counter) || variableName(counter).isEmpty()) return false;
            }
            blocks.append(Block::Counter);
        } else if (word == "next" || word == "step") {
            if (blocks.isEmpty() || blocks.takeLast() != Block::Counter) return false;
        } else if (word == "do") {
            blocks.append(Block::DoBody);
        } else if (word == "until") {
            if (blocks.isEmpty() || blocks.last() != Block::DoBody) return false;
            blocks.last() = Block::DoTest;
        } else if (word == "while") {
            blocks.append(Block::WhileTest);
        } else if (word == "repeat") {
            if (blocks.isEmpty() || blocks.last() != Block::WhileTest) return false;
            blocks.last() = Block::WhileBody;
        } else if (word == "if" || word == "iferr") {
            blocks.append(Block::Test);
        } else if (word == "case") {
            blocks.append(Block::FirstCaseTest);
        } else if (word == "then") {
            if (blocks.isEmpty()) return false;
            if (blocks.last() == Block::Test) blocks.last() = Block::TrueBranch;
            else if (blocks.last() == Block::FirstCaseTest || blocks.last() == Block::CaseTest) {
                blocks.last() = Block::CaseTest;
                blocks.append(Block::CaseBody);
            } else return false;
        } else if (word == "else") {
            if (blocks.isEmpty() || blocks.last() != Block::TrueBranch) return false;
            blocks.last() = Block::FalseBranch;
        } else if (word == "end") {
            if (blocks.isEmpty() || (blocks.last() != Block::TrueBranch &&
                blocks.last() != Block::FalseBranch && blocks.last() != Block::WhileBody &&
                blocks.last() != Block::DoTest && blocks.last() != Block::CaseBody &&
                blocks.last() != Block::CaseTest)) return false;
            blocks.removeLast();
        } else if (word == "undo" || word == "redo" ||
            word.startsWith(':') || (word.startsWith('/') && word.size() > 1) || reports.contains(word)) return false;
        if (blocks.size() > 32) return false;
    }
    if (at) *at = words.size() - 1;
    return blocks.isEmpty();
}

void Backend::debugCall(const QString &name, Observer callback) {
    observer = std::move(callback);
    unwinding = false;
    const auto reset = qScopeGuard([&] { observer = {}; });
    press("call", name);
}

// Each binding list lives on the evaluator stack until the matching
// Leave event. Materialize exact values only when a paused view asks.
QVariantList Backend::debugLocals(int index) const {
    const auto scopes = debugScopes.value(index);
    if (!scopes) return {};
    QVariantList result;
    for (int i = scopes->size() - 1; i >= 0; --i) {
        const auto &scope = scopes->at(i);
        for (auto it = scope.cbegin(); it != scope.cend(); ++it) {
            auto value = inspectValue(it.value());
            value.insert("name", it.key());
            value.insert("scope", i + 1);
            result.append(value);
        }
    }
    return result;
}

void Backend::enterFrame(const QString &name, const QString &source, QList<SourceRange> sites, const Scopes &bindings) {
    debugScopes.append(&bindings);
    frames.append({++nextFrame, name, source, std::move(sites)});
    observer(*this, DebugEvent::Enter, frames, {}, false);
}

void Backend::leaveFrame() {
    observer(*this, DebugEvent::Leave, frames, {}, false);
    frames.removeLast();
    debugScopes.removeLast();
}

bool Backend::beforeInstruction(int index, bool trapping) {
    frames.last().instruction = index;
    frames.last().trapping = trapping;
    unwinding = !observer(*this, DebugEvent::Before, frames, {}, false);
    return !unwinding;
}

QString Backend::instructionError(const QString &error, int &remaining) {
    // Report the innermost failure once, before IFERR restores the operands.
    if (observer && !unwinding) {
        unwinding = true;
        const bool caught = remaining >= 0 && std::any_of(frames.cbegin(), frames.cend(),
            [](const DebugFrame &f) { return f.trapping; });
        if (!observer(*this, DebugEvent::Error, frames, error, caught)) {
            remaining = -1;
            return tr("Program cancelled");
        }
    }
    return error;
}

QStringList Backend::programTokens(const QString &source, QList<SourceRange> *positions) const {
    // Local bodies execute inline. Other nested programs are single data
    // objects, including while scanning skipped branches and IFERR handlers.
    QList<SourceRange> sites;
    auto tokens = tokenize(source.mid(3, source.size() - 6), true, positions ? &sites : nullptr);
    for (int i = 0; i < tokens.size(); ++i) {
        if (tokens[i] == "->") i = tokens.indexOf("<<", i + 1);
        else if (tokens[i] == "<<") {
            int end = i, nesting = 1;
            while (nesting) {
                ++end;
                if (tokens[end] == "<<") ++nesting;
                if (tokens[end] == ">>") --nesting;
            }
            tokens[i] = tokens.mid(i, end - i + 1).join(' ');
            tokens.remove(i + 1, end - i);
            if (positions) {
                sites[i].end = sites[end].end;
                sites.remove(i + 1, end - i);
            }
        }
    }
    if (positions) {
        for (auto &site : sites) { site.start += 3; site.end += 3; }
        for (int i = 0; i < tokens.size(); ++i) {
            int end = i;
            if (tokens[i] == "->") end = tokens.indexOf("<<", i + 1);
            else if (tokens[i] == "for") ++end;
            else if (tokens[i] != ">>" && !controlWords.contains(tokens[i])) instruction(tokens, end);
            sites[i].end = sites[end].end;
            while (i < end) sites[++i] = {-1, -1};
        }
        *positions = std::move(sites);
    }
    return tokens;
}

QString Backend::runProgram(const QString &source, int depth, int &remaining, const QString &name) {
    if (source.isEmpty()) return tr("Unknown variable");
    // Resource limits must propagate through every enclosing iferr.
    auto limitExceeded = [&] {
        remaining = -1;
        return tr("Program limit exceeded");
    };
    if (depth >= 32) return limitExceeded();
    // Each invocation owns its local scopes. Called programs get their own list.
    QList<QMap<QString, Value>> scopes;
    QList<SourceRange> sites;
    const auto tokens = programTokens(source, observer ? &sites : nullptr);
    if (observer) {
        enterFrame(name, source, std::move(sites), scopes);
    }
    const auto leave = qScopeGuard([&] { if (observer) leaveFrame(); });
    struct Counter {
        int bodyStart;
        Value finish;
        bool named;
        Value hidden;
    };
    QList<Counter> counters;
    const auto opensBlock = [](const QString &word) {
        return word == "if" || word == "iferr" || word == "case" || word == "while" || word == "do";
    };
    // Only a case clause gives then its own matching end. Identify these
    // even in skipped code, where the active branch stack is unavailable.
    QSet<int> caseClauses;
    QMap<int, int> handlers;
    if (tokens.contains("iferr") || tokens.contains("case")) {
        QList<int> blocks;
        for (int i = 0; i < tokens.size(); ++i) {
            const auto &word = tokens[i];
            if (opensBlock(word)) blocks.append(i);
            else if (word == "end") blocks.removeLast();
            else if (word == "then") {
                const int open = blocks.last();
                if (tokens[open] == "iferr") handlers.insert(open, i);
                if (tokens[open] == "case") {
                    caseClauses.insert(i);
                    blocks.append(i);
                }
            }
        }
    }
    struct Trap {
        int handler;
        qsizetype branches, scopes, counters;
    };
    QList<Trap> traps;
    // Each active end matches the index of its opening keyword.
    QList<int> branches;
    int skipping = 0;
    auto executeToken = [&](int &i) -> QString {
        const auto &token = tokens[i];
        // Skip the inactive branch without evaluating its tests or binding locals.
        if (skipping) {
            if (opensBlock(token) || caseClauses.contains(i)) ++skipping;
            else if (token == "end") {
                if (--skipping == 0) branches.removeLast();
            }
            else if (token == "else" && skipping == 1) skipping = 0;
            return {};
        }
        if (opensBlock(token)) {
            branches.append(i);
            if (token == "iferr")
                traps.append({handlers.value(i), branches.size(), scopes.size(), counters.size()});
            return {};
        }
        if (token == "then" && tokens[branches.last()] == "iferr") {
            // Reaching then normally means the protected commands succeeded.
            traps.removeLast();
            skipping = 1;
            return {};
        }
        if (token == "until") return {}; // The test follows and end consumes it.
        if (token == "end" && tokens[branches.last()] != "do") {
            const int open = branches.takeLast();
            if (tokens[open] == "while") i = open - 1;
            // A completed case clause skips all later tests and the default.
            else if (tokens[open] == "then") skipping = 1;
            return {};
        }
        if (token == "then" || token == "repeat" || token == "end") {
            if (state.stack.isEmpty()) return tr("Need X value");
            const auto test = state.stack.takeLast();
            if (!test.isUnitlessReal()) return tr("Invalid number");
            if (token == "end") {
                const int open = branches.takeLast();
                if (test.text == "0") i = open - 1;
            } else {
                if (caseClauses.contains(i)) branches.append(i);
                if (test.text == "0") skipping = 1;
            }
            return {};
        }
        if (token == "else") {
            skipping = 1;
            return {};
        }
        if (token == "for" || token == "start") {
            if (state.stack.size() < 2) return tr("Not enough arguments");
            const auto finish = state.stack.takeLast();
            const auto start = state.stack.takeLast();
            if (!start.isUnitlessReal() || !finish.isUnitlessReal()) return tr("Invalid number");
            if (token == "for") {
                ++i;
                scopes.append(QMap<QString, Value>{{tokens[i], start}});
                counters.append({i + 1, finish, true, {}});
            } else {
                counters.append({i + 1, finish, false, start});
            }
            return {};
        }
        if (token == "next" || token == "step") {
            auto increment = Value::real("1");
            if (token == "step") {
                if (state.stack.isEmpty()) return tr("Need X value");
                increment = state.stack.takeLast();
                if (!increment.isUnitlessReal()) return tr("Invalid number");
                if (increment.text == "0") return tr("Loop increment cannot be zero");
            }
            const bool descending = increment.text.startsWith('-');
            auto &loop = counters.last();
            auto &counter = loop.named ? scopes.last().first() : loop.hidden;
            if (!counter.isUnitlessReal()) return tr("Invalid number");
            // Increment privately, without consuming a stack level or changing LASTARG.
            if (Decimal::compare(descending ? ">" : "<", counter.magnitude(), loop.finish.magnitude())) {
                Value next;
                if ((counter.exact() && !counter.fraction.contains("π")) ||
                    (increment.exact() && !increment.fraction.contains("π"))) {
                    const auto sum = Decimal::fractionOperation("+", increment.magnitude(), counter.magnitude());
                    if (sum.error != Decimal::Error::None) return tr("Numeric overflow");
                    next = Value::real(sum.decimal);
                    next.fraction = sum.label;
                } else {
                    const auto sum = Decimal::calculate("+", increment.text, counter.text, 0);
                    if (sum.error == Decimal::Error::Underflow) return tr("Numeric underflow");
                    if (sum.error != Decimal::Error::None) return tr("Numeric overflow");
                    next = Value::real(sum.value);
                }
                if (next.text == counter.text && !next.exact()) return limitExceeded();
                if (Decimal::compare(descending ? ">=" : "<=", next.magnitude(), loop.finish.magnitude())) {
                    counter = std::move(next);
                    i = loop.bodyStart - 1;
                    return {};
                }
            }
            if (loop.named) scopes.removeLast();
            counters.removeLast();
            return {};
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
            return {};
        }
        if (tokens[i] == ">>") {
            scopes.removeLast();
            return {};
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
            return {};
        }
        // Only the outer execute() takes an undo snapshot and emits changed().
        return apply(step.action, step.payload, depth + 1, remaining, &scopes);
    };
    for (int i = 0; i < tokens.size(); ++i) {
        if (--remaining < 0) return instructionError(tr("Program limit exceeded"), remaining);
        if (observer && !skipping && !beforeInstruction(i, !traps.isEmpty())) {
            remaining = -1;
            return tr("Program cancelled");
        }
        if (traps.isEmpty()) {
            const auto error = executeToken(i);
            if (!error.isEmpty()) return instructionError(error, remaining);
            continue;
        }
        // Restore only the failing instruction, keeping earlier successful work.
        const State before = state;
        const auto displayBefore = lcd;
        const auto error = executeToken(i);
        if (error.isEmpty()) continue;
        const auto failure = instructionError(error, remaining);
        if (remaining < 0) return failure;
        state = before;
        lcd = displayBefore;
        const auto trap = traps.takeLast();
        branches.resize(trap.branches);
        scopes.resize(trap.scopes);
        counters.resize(trap.counters);
        i = trap.handler;
    }
    return {};
}
