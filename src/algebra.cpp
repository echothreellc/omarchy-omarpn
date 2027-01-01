#include "backend.h"
#include <QScopeGuard>
#include <QScopedValueRollback>
#include <algorithm>
#include <QRegularExpression>

namespace {
// Each expression compiles to postfix terms that produce one value.
// Restrict operations to known arities to protect the stack below the inputs.
struct Term {
    enum Kind { Number, Variable, Operation, Call } kind;
    QString text;
    int arity = 0;
    int index = 0;
};
}

static const QStringList unary = QString(
    "sqrt sq square re im conj inv neg sign abs trn idn det trace rank cond rref egvl arg fact ln log exp ten sin cos tan asin acos atan "
    "sinh cosh tanh asinh acosh atanh").split(' ');
static const QStringList binary{"root", "logx", "mod", "dot", "cross", "lsq"};

static const QMap<QString, QString> functionalCalls{
    {"Sqrt", "sqrt"}, {"Power", "^"}, {"Factorial", "fact"}, {"Abs", "abs"},
    {"Log", "ln"}, {"Exp", "exp"}, {"Sin", "sin"}, {"Cos", "cos"}, {"Tan", "tan"},
    {"ArcSin", "asin"}, {"ArcCos", "acos"}, {"ArcTan", "atan"},
    {"Sinh", "sinh"}, {"Cosh", "cosh"}, {"Tanh", "tanh"},
    {"ArcSinh", "asinh"}, {"ArcCosh", "acosh"}, {"ArcTanh", "atanh"}
};

QStringList Backend::algebraFunctions(Syntax syntax) {
    return syntax == Syntax::Functional ? functionalCalls.keys() : unary + binary;
}

class Backend::Algebra {
    bool functional = false;
    QStringList tokens;
    int pos = 0;

    bool take(const QString &word) {
        if (tokens.value(pos) != word) return false;
        ++pos;
        return true;
    }

    static bool name(const QString &token) {
        return validName(token) && !variableName(token).isEmpty();
    }

    bool expression(int minimum, int depth) {
        if (depth > 64 || pos >= tokens.size()) return false;
        const int index = pos;
        const auto token = tokens[pos++];
        if (token == "(") {
            if (!expression(0, depth + 1) || !take(")")) return false;
        } else if (token == "+" || token == "-") {
            if (!expression(3, depth + 1)) return false;
            if (token == "-") terms.append({Term::Operation, "neg", 0, index});
        } else if (token.front().isDigit() || token.front() == '.') {
            terms.append({Term::Number, token, 0, index});
        } else if (token.front().isLetter() && take(functional ? "[" : "(")) {
            const QString close = functional ? "]" : ")";
            const auto begin = terms.size();
            auto second = begin;
            int count = 0;
            if (!take(close)) {
                do {
                    if (count == 1) second = terms.size();
                    if (++count > 100 || !expression(0, depth + 1)) return false;
                } while (take(","));
                if (!take(close)) return false;
            }
            if (functional) {
                auto op = functionalCalls.value(token);
                if (token == "Log" && count == 2) {
                    // Log[base,value] compiles to value base logx. Move whole subexpressions.
                    std::rotate(terms.begin() + begin, terms.begin() + second, terms.end());
                    op = "logx";
                } else if (op.isEmpty() || count != (op == "^" ? 2 : 1)) {
                    pos = index;
                    return false;
                }
                terms.append({Term::Operation, op, 0, index});
            } else if (unary.contains(token) || binary.contains(token)) {
                if (count != (binary.contains(token) ? 2 : 1)) return false;
                terms.append({Term::Operation, token, 0, index});
            } else {
                if (!name(token)) return false;
                terms.append({Term::Call, token, count, index});
            }
        } else if (functional && (token == "Pi" || token == "E")) {
            terms.append({Term::Operation, token == "Pi" ? "pi" : "euler", 0, index});
        } else if (!functional && (token == "pi" || token == "tau" || token == "phi" || token == "euler")) {
            terms.append({Term::Operation, token, 0, index});
        } else {
            if (!name(token)) { --pos; return false; }
            terms.append({Term::Variable, token, 0, index});
        }
        while (pos < tokens.size()) {
            const auto op = tokens[pos];
            const int precedence = op == "^" ? 3 : op == "*" || op == "/" ? 2
                                 : op == "+" || op == "-" ? 1 : -1;
            if (precedence < minimum) break;
            const int operation = pos++;
            // Powers associate right and bind more tightly than unary minus.
            if (!expression(precedence + (op != "^"), depth + 1)) return false;
            terms.append({Term::Operation, op, 0, operation});
        }
        return true;
    }

public:
    bool radians() const { return functional; }
    bool parseObject(const QString &source, bool locate = false) {
        if (source.startsWith("fun'")) return parse(source.mid(3), locate, Syntax::Functional);
        return parse(source, locate);
    }
    QString function;
    QStringList parameters;
    QList<Term> terms;

    void appendSites(QList<SourceRange> &sites) const {
        sites.reserve(terms.size());
        for (const auto &term : terms) sites.append(offsets.at(term.index));
    }

    SourceRange failure() const {
        return offsets.value(pos, end);
    }
    QList<SourceRange> offsets;
    SourceRange end{};
    bool parse(const QString &source, bool locate = false, Syntax syntax = Syntax::Algebraic) {
        functional = syntax == Syntax::Functional;
        if (source.size() < 3 || source.size() > 65536 || !source.startsWith('\'') || !source.endsWith('\'')) return false;
        static const QRegularExpression lexeme(
            R"([a-zA-Z][a-zA-Z_0-9]*|(?:[0-9]+(?:\.[0-9]*)?|\.[0-9]+)(?:[eE][+-]?[0-9]+)?|[+*/^(),=\[\]-])");
        for (int offset = 1; offset < source.size() - 1;) {
            if (source[offset].isSpace()) {
                ++offset;
                continue;
            }
            const auto match = lexeme.match(source, offset, QRegularExpression::NormalMatch,
                                            QRegularExpression::AnchorAtOffsetMatchOption);
            if (!match.hasMatch() || tokens.size() >= instructionLimit) {
                end = {offset, offset + 1};
                pos = tokens.size();
                return false;
            }
            if (locate) offsets.append({offset, match.capturedEnd()});
            tokens.append(match.captured());
            offset = match.capturedEnd();
        }
        end = {source.size() - 1, source.size() - 1};
        if (tokens.contains("=")) {
            if (functional) return false;
            function = tokens.value(pos++);
            if (!name(function) || !take("(")) return false;
            if (!take(")")) {
                do {
                    const auto parameter = tokens.value(pos++);
                    if (!name(parameter) || parameters.contains(parameter) || parameters.size() >= 100) return false;
                    parameters.append(parameter);
                } while (take(","));
                if (!take(")")) return false;
            }
            if (!take("=")) return false;
        }
        return expression(0, 0) && pos == tokens.size();
    }
};

QStringList Backend::expressionTokens(const QString &source, Syntax syntax) {
    Algebra parsed;
    if (!parsed.parse("'" + source + "'", false, syntax) || !parsed.function.isEmpty()) return {};
    QStringList result;
    for (const auto &term : parsed.terms) {
        if (term.kind == Term::Variable || term.kind == Term::Call) return {};
        result.append(term.text == "sq" ? "square" : term.text);
    }
    return result;
}

QString Backend::expression(const QString &source, SourceRange *at, Syntax syntax) {
    Algebra parsed;
    const bool valid = parsed.parse("'" + source + "'", true, syntax) && parsed.function.isEmpty();
    SourceRange site = parsed.failure();
    auto errorAt = [&](const QString &error) {
        if (at) *at = {qMax<qsizetype>(0, site.start - 1), qMax<qsizetype>(0, site.end - 1)};
        message = error;
        return message;
    };
    if (!valid || editing()) return errorAt(tr("Invalid expression"));
    if (state.stack.size() >= 100) return errorAt(tr("Stack full"));

    Backend scratch;
    scratch.state = state;
    scratch.state.stack.clear();
    int remaining = instructionLimit;
    const auto error = scratch.evaluateAlgebraic({}, 0, remaining, 0, {}, {}, &parsed, &site);
    if (!error.isEmpty()) return errorAt(error);
    if (scratch.state.stack.size() != 1) return errorAt(tr("Invalid expression"));
    execute({}, {}, {}, 0, nullptr, nullptr, &scratch.state.stack.last(), true);
    return message;
}

QList<Backend::Definition> Backend::definitions() const {
    QList<Definition> result;
    for (auto it = state.variables.cbegin(); it != state.variables.cend(); ++it) {
        if (it->isProgram()) result.append({Definition::Program, it.key(), it->text, {}, {}});
        else if (it->isEquation()) {
            Algebra parsed;
            parsed.parse(it->text);
            result.append({Definition::Function, it.key(), it->text, parsed.function, parsed.parameters});
        }
    }
    return result;
}

QList<Backend::SourceRange> Backend::debugSites(const QString &canonical) const {
    if (canonical.startsWith('\'')) {
        Algebra parsed;
        if (!parsed.parse(canonical, true)) return {};
        QList<SourceRange> sites;
        parsed.appendSites(sites);
        return sites;
    }
    QList<SourceRange> sites;
    if (validProgram(canonical)) programTokens(canonical, &sites);
    return sites;
}

bool Backend::validFunctional(const QString &source) {
    Algebra parsed;
    return source.startsWith("fun'") && parsed.parseObject(source);
}

bool Backend::validInputExpression(const QString &reply, Syntax syntax) {
    Algebra parsed;
    return parsed.parse("'" + reply + "'", false, syntax) && parsed.function.isEmpty();
}

bool Backend::validAlgebraic(const QString &source, SourceRange *at) {
    Algebra algebra;
    const bool valid = algebra.parse(source, at != nullptr);
    if (!valid && at) *at = algebra.failure();
    return valid;
}

QString Backend::evaluateAlgebraic(const QString &source, int depth, int &remaining, int arity,
                                   const QList<QMap<QString, Value>> &scopes, const QString &name,
                                   const Algebra *compiled, SourceRange *at) {
    if (depth >= 32) {
        remaining = -1;
        return tr("Program limit exceeded");
    }
    Algebra parsed;
    const bool fun = source.startsWith("fun'");
    if (!compiled && !parsed.parseObject(source, bool(observer))) return tr("Invalid expression");
    const auto &algebra = compiled ? *compiled : parsed;
    QScopedValueRollback angle(state.angle, algebra.radians() ? Angle::Radians : state.angle);
    Scopes bindings;
    if (observer) {
        QList<SourceRange> sites;
        algebra.appendSites(sites);
        if (fun) for (auto &site : sites) { site.start += 3; site.end += 3; }
        enterFrame(name, source, std::move(sites), bindings);
    }
    const auto leave = qScopeGuard([&] { if (observer) leaveFrame(); });
    const int count = algebra.parameters.size();
    if (arity >= 0 && arity != count) return instructionError(tr("Wrong number of arguments"), remaining);
    auto &stack = state.stack;
    if (stack.size() < count) return instructionError(tr("Not enough arguments"), remaining);
    QMap<QString, Value> locals;
    for (int i = count - 1; i >= 0; --i)
        locals.insert(algebra.parameters[i], stack.takeLast());
    if (algebra.function.isEmpty()) {
        for (const auto &scope : scopes)
            locals.insert(scope);
    }
    if (observer) bindings.append(locals);
    int index = 0;
    for (const auto &term : algebra.terms) {
        if (at) *at = algebra.offsets.at(term.index);
        if (--remaining < 0) return instructionError(tr("Program limit exceeded"), remaining);
        if (observer && !beforeInstruction(index++)) {
            remaining = -1;
            return tr("Program cancelled");
        }
        QString error;
        switch (term.kind) {
        case Term::Number:
            error = apply("paste", term.text, depth + 1, remaining);
            break;
        case Term::Operation:
            error = apply(term.text, {}, depth + 1, remaining);
            break;
        case Term::Variable: {
            const auto value = locals.contains(term.text) ? locals.value(term.text) : state.variables.value(term.text);
            if (value.isMissing()) return instructionError(tr("Unknown variable"), remaining);
            if (!value.isScalar() && !value.isComplex() && !value.isArray()) return instructionError(tr("Invalid number"), remaining);
            if (stack.size() >= 100) return instructionError(tr("Stack full"), remaining);
            stack.append(value);
            break;
        }
        case Term::Call: {
            const auto fn = state.variables.value(term.text);
            if (!fn.isEquation()) return instructionError(tr("Unknown function"), remaining);
            error = evaluateAlgebraic(fn.text, depth + 1, remaining, term.arity, {}, term.text);
            break;
        }
        }
        if (!error.isEmpty()) return instructionError(error, remaining);
    }
    return {};
}
