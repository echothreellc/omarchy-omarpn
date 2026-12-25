#include "backend.h"
#include <QRegularExpression>

namespace {
// Each expression compiles to postfix terms that produce one value.
// Restrict operations to known arities to protect the stack below the inputs.
struct Term {
    enum Kind { Number, Variable, Operation, Call } kind;
    QString text;
    int arity = 0;
};
}

class Backend::Algebra {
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
        const auto token = tokens[pos++];
        if (token == "(") {
            if (!expression(0, depth + 1) || !take(")")) return false;
        } else if (token == "+" || token == "-") {
            if (!expression(3, depth + 1)) return false;
            if (token == "-") terms.append({Term::Operation, "neg"});
        } else if (token.front().isDigit() || token.front() == '.') {
            terms.append({Term::Number, token});
        } else if (token.front().isLetter() && take("(")) {
            int count = 0;
            if (!take(")")) {
                do {
                    if (++count > 100 || !expression(0, depth + 1)) return false;
                } while (take(","));
                if (!take(")")) return false;
            }
            static const QStringList unary = QString(
                "sqrt sq square re im conj inv neg sign abs trn idn det trace rank cond rref egvl arg fact ln log exp ten sin cos tan asin acos atan "
                "sinh cosh tanh asinh acosh atanh").split(' ');
            static const QStringList binary{"root", "logx", "mod", "dot", "cross", "lsq"};
            if (unary.contains(token) || binary.contains(token)) {
                if (count != (binary.contains(token) ? 2 : 1)) return false;
                terms.append({Term::Operation, token});
            } else {
                if (!name(token)) return false;
                terms.append({Term::Call, token, count});
            }
        } else if (token == "pi" || token == "tau" || token == "phi" || token == "euler") {
            terms.append({Term::Operation, token});
        } else {
            if (!name(token)) { --pos; return false; }
            terms.append({Term::Variable, token});
        }
        while (pos < tokens.size()) {
            const auto op = tokens[pos];
            const int precedence = op == "^" ? 3 : op == "*" || op == "/" ? 2
                                 : op == "+" || op == "-" ? 1 : -1;
            if (precedence < minimum) break;
            ++pos;
            // Powers associate right and bind more tightly than unary minus.
            if (!expression(precedence + (op != "^"), depth + 1)) return false;
            terms.append({Term::Operation, op});
        }
        return true;
    }

public:
    QString function;
    QStringList parameters;
    QList<Term> terms;

    SourceRange failure() const {
        return offsets.value(pos, end);
    }
    QList<SourceRange> offsets;
    SourceRange end{};
    bool parse(const QString &source, bool locate = false) {
        if (source.size() < 3 || source.size() > 65536 || !source.startsWith('\'') || !source.endsWith('\'')) return false;
        static const QRegularExpression lexeme(
            R"([a-zA-Z][a-zA-Z_0-9]*|(?:[0-9]+(?:\.[0-9]*)?|\.[0-9]+)(?:[eE][+-]?[0-9]+)?|[+*/^(),=-])");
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

bool Backend::validAlgebraic(const QString &source, SourceRange *at) {
    Algebra algebra;
    const bool valid = algebra.parse(source, at != nullptr);
    if (!valid && at) *at = algebra.failure();
    return valid;
}

QString Backend::evaluateAlgebraic(const QString &source, int depth, int &remaining, int arity,
                                   const QList<QMap<QString, Value>> &scopes) {
    if (depth >= 32) {
        remaining = -1;
        return tr("Program limit exceeded");
    }
    Algebra algebra;
    if (!algebra.parse(source)) return tr("Invalid expression");
    const int count = algebra.parameters.size();
    if (arity >= 0 && arity != count) return tr("Wrong number of arguments");
    auto &stack = state.stack;
    if (stack.size() < count) return tr("Not enough arguments");
    QMap<QString, Value> locals;
    for (int i = count - 1; i >= 0; --i)
        locals.insert(algebra.parameters[i], stack.takeLast());
    if (algebra.function.isEmpty()) {
        for (const auto &scope : scopes)
            locals.insert(scope);
    }
    for (const auto &term : algebra.terms) {
        if (--remaining < 0) return tr("Program limit exceeded");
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
            if (value.isMissing()) return tr("Unknown variable");
            if (!value.isScalar() && !value.isComplex() && !value.isArray()) return tr("Invalid number");
            if (stack.size() >= 100) return tr("Stack full");
            stack.append(value);
            break;
        }
        case Term::Call: {
            const auto fn = state.variables.value(term.text);
            if (!fn.isEquation()) return tr("Unknown function");
            error = evaluateAlgebraic(fn.text, depth + 1, remaining, term.arity);
            break;
        }
        }
        if (!error.isEmpty()) return error;
    }
    return {};
}
