#include "llm_interpretation.h"
#include "restricted.h"
#include "unitdecision.h"
#include <QRegularExpression>
#include <algorithm>
#include <stdexcept>

namespace Interpretation {
namespace {
struct Source {
    QString spelling, key;
    bool used = false;
};

// Compare digit strings exactly, including the sign of zero. No rounding or
// locale-dependent conversion through double.
QString key(QString number) {
    number.replace(QChar(0x2212), '-').replace(',', '.');
    const bool negative = number.startsWith('-');
    if (negative || number.startsWith('+')) number.remove(0, 1);
    if (number.contains('.')) {
        while (number.endsWith('0')) number.chop(1);
        if (number.endsWith('.')) number.chop(1);
    }
    qsizetype first = 0;
    while (first < number.size() && number.at(first) == '0') ++first;
    auto digits = number.mid(first);
    if (digits.isEmpty() || digits.startsWith('.')) digits.prepend('0');
    if (negative) digits.prepend('-');
    return digits;
}

bool scan(const QString &question, QList<Source> &sources) {
    // Match whole candidates before interpreting punctuation. Never bind
    // fragments of a grouped number, exponent or malformed decimal.
    static const QRegularExpression candidate(
        R"([+−-]?(?:[0-9]+|[.,][0-9]+)(?:[.,][0-9]+)*)");
    static const QRegularExpression power(R"(([A-Za-z]+)\^\z)");
    static const QRegularExpression grouped(R"([0-9][ '\x{2019}\x{00a0}\x{202f}][0-9]{3}(?![0-9]))");
    static const QRegularExpression ambiguous(R"(\A[+−-]?[1-9][0-9]{0,2}[.,][0-9]{3}\z)");
    static const QRegularExpression detachedSign(R"([−-]\s+[0-9])");
    static const QRegularExpression trailingUnit(R"(([A-Za-z]+(?:\^[23])?)\z)");
    if (grouped.match(question).hasMatch()) return false;
    auto signs = detachedSign.globalMatch(question);
    while (signs.hasNext()) {
        const auto prefix = question.left(signs.next().capturedStart()).trimmed();
        if (prefix.isEmpty()) return false;
        if (prefix.back().isDigit() || prefix.endsWith(')')) continue;
        const auto unit = trailingUnit.match(prefix);
        if (!unit.hasMatch() || !Decimal::validUnit(unit.captured(1))) return false;
    }
    auto matches = candidate.globalMatch(question);
    while (matches.hasNext()) {
        const auto match = matches.next();
        const auto start = match.capturedStart(), end = match.capturedEnd();
        const auto before = start ? question.at(start-1) : QChar();
        auto raw = match.captured();
        if (before == '^') {
            const auto base = power.match(question.left(start));
            if (base.hasMatch() && Decimal::unitSymbols().contains(base.captured(1))) {
                if (!Decimal::validUnit(base.captured(1) + "^" + raw)) return false;
                continue;
            }
        }
        if (before.isLetter() || before.isDigit() || before == '_' || before == '.' ||
            before == ',' || before == '+' || before == '-' || before == QChar(0x2212)) {
            // A sign immediately following a number is a binary operator.
            if (!before.isDigit() || !QStringLiteral("+−-").contains(raw.front())) return false;
            raw.remove(0, 1);
        }
        if (end < question.size() && (question.at(end) == 'e' || question.at(end) == 'E') &&
            end+1 < question.size() && (question.at(end+1).isDigit() ||
                QStringLiteral("+−-").contains(question.at(end+1)))) return false;
        if (raw.count('.') + raw.count(',') > 1 || ambiguous.match(raw).hasMatch()) return false;
        sources.append({raw, key(raw)});
    }
    return true;
}

QString failure(const Restricted::Calculation &calc) {
    using Error = Restricted::Error;
    switch (calc.error()) {
    case Error::TokenLimit: return "token_limit";
    case Error::DepthLimit: return "depth_limit";
    case Error::Magnitude: return "magnitude";
    case Error::Underflow: return "underflow";
    case Error::ResultCount: return "result_count";
    case Error::Timeout: return "timeout";
    case Error::Arithmetic:
        return calc.arithmeticError() == Decimal::Error::IncompatibleUnits ? "incompatible_units" : "arithmetic";
    default: return "invalid_expression";
    }
}
}

QJsonObject validate(const Reply &reply, const QString &question, const QString &category,
                     const QString &angle) {
    const auto fail = [](const QString &reason) {
        return QJsonObject{{"kind","rejected"},{"reason",reason}};
    };
    if (reply.outcome != Terminal::Llm::Outcome::Solved || question.trimmed().isEmpty() ||
        question.toUtf8().size() > 8192) return fail("invalid_question");
    if (angle != "DEG" && angle != "RAD" && angle != "GRAD") return fail("invalid_angle");
    QList<Source> sources;
    const bool needsDigits = !reply.quantities.isEmpty() ||
        std::any_of(reply.tokens.cbegin(), reply.tokens.cend(), [](const auto &token) {
            return token.back().isDigit();
        });
    if (!scan(question, sources) || (needsDigits && sources.isEmpty()))
        return {{"kind","clarification"},{"reason","explicit_digits_required"}};

    QJsonArray bindings;
    auto bind = [&](const QString &literal, const QString &name) {
        const auto wanted = key(literal.section('_', 0, 0));
        for (qsizetype i = 0; i < sources.size(); ++i) {
            auto &source = sources[i];
            if (source.used || source.key != wanted) continue;
            source.used = true;
            bindings.append(QJsonObject{{"name",name},{"quantity",literal},
                                        {"occurrence",i+1},{"source",source.spelling}});
            return true;
        }
        return false;
    };
    const auto &values = reply.quantities;
    bool measured = false;
    for (qsizetype i = 0; i < values.size(); ++i) {
        if (!bind(values[i], QString(QChar(char('A'+i))))) return fail("unbound_quantity");
        measured |= values[i].contains('_');
    }
    if (!measured && (!reply.target.isEmpty() || Terminal::Llm::UnitDecision::isPhysical(category)))
        return fail("missing_units");

    QStringList expanded, constants;
    QList<bool> used(values.size(), false);
    for (const auto &word : reply.tokens) {
        if (word.size() == 1 && word.front() >= 'A' && word.front() <= 'P') {
            const auto index = word.front().unicode() - 'A';
            if (index >= values.size()) return fail("unknown_reference");
            used[index] = true;
            expanded << values[index];
            continue;
        }
        if (word == "pi" || word == "euler") {
            constants << word;
        } else if (word.back().isDigit()) {
            if (!values.isEmpty() || !bind(word, QString::number(expanded.size()+1))) {
                if (word != "2" && word != "100") return fail("unbound_literal");
                constants << word;
            }
        }
        expanded << word;
    }
    if (used.contains(false)) return fail("unused_reference");
    if (!reply.target.isEmpty()) expanded << "1_" + reply.target << "convert";
    const auto functions = Terminal::Knowledge::discover(question, {}, Terminal::Knowledge::FunctionMode::Full, angle);
    QString value, unit;
    try {
        const auto calc = Restricted::Calculation::evaluate(Restricted::Profile::Story, expanded, {},
            QDeadlineTimer::Forever, functions.tokens, angle == "RAD" ? 0 : angle == "GRAD" ? 400 : 360, measured);
        if (calc.error() != Restricted::Error::None) return fail(failure(calc));
        value = calc.fullText();
        unit = calc.unit();
    } catch (const std::invalid_argument &) {
        // The frozen evaluator can pass an empty second coefficient to
        // GMP for unary quantity operations. Record an engine failure.
        return fail("evaluator_error");
    }

    QJsonArray unused;
    for (qsizetype i = 0; i < sources.size(); ++i)
        if (!sources[i].used)
            unused.append(QJsonObject{{"occurrence",i+1},{"source",sources[i].spelling}});
    return {{"kind","review"},{"question",question},{"bindings",bindings},{"unused",unused},
            {"constants",QJsonArray::fromStringList(constants)},{"target",reply.target},
            {"rpn",reply.tokens.join(' ')},{"expanded",expanded.join(' ')},
            {"value",value},{"unit",unit}};
}
}
