#include "calculate.h"
#include "restricted.h"

#include <QFile>
#include <QJsonArray>
#include <QJsonDocument>
#include <cmath>

namespace Mcp {
QJsonObject toolDescription() {
    static const auto description = [] {
        QFile schema(":/mcp/calculate.json");
        if (!schema.open(QIODevice::ReadOnly)) return QJsonObject{};
        return QJsonDocument::fromJson(schema.readAll()).object();
    }();
    return description;
}

namespace {
QJsonObject failure(const char *code, const char *message, int index = -1) {
    QJsonObject error{{"code", code}, {"message", message}};
    if (index >= 0) error.insert("tokenIndex", index);
    return {{"ok", false}, {"error", error}};
}
}

QJsonObject timeoutResult() {
    return failure("TIMEOUT", "Calculation deadline exceeded.");
}

QJsonObject calculate(const QJsonObject &arguments, const std::atomic_bool &cancelled,
                      QDeadlineTimer deadline) {
    using namespace Restricted;
    const auto precision = arguments.value("significantDigits");
    if (!arguments.value("tokens").isArray() ||
        arguments.size() != (precision.isUndefined() ? 1 : 2))
        return failure("INVALID_ARGUMENT", "Expected tokens and optional significantDigits.");
    const double digits = precision.isUndefined() ? 10 : precision.toDouble();
    if (!precision.isUndefined() && (!precision.isDouble() || digits != std::trunc(digits)))
        return failure("INVALID_ARGUMENT", "significantDigits must be an integer.");
    if (digits < 1 || digits > 64)
        return failure("UNSUPPORTED_PRECISION", "Choose 1 to 64 significant digits.");

    const auto input = arguments.value("tokens").toArray();
    if (input.size() > 128) return failure("TOKEN_LIMIT", "At most 128 tokens are supported.");
    QStringList tokens;
    for (const auto &item : input) {
        if (!item.isString()) return failure("INVALID_ARGUMENT", "Expected a string token.", tokens.size());
        tokens.append(item.toString());
    }
    const auto result = Calculation::evaluate(Profile::MCP, tokens,
                                              [&] { return cancelled.load(); }, deadline);
    const auto index = result.errorIndex();
    switch (result.error()) {
    case Error::None:
        return {{"ok", true}, {"storageDigits", 64},
                {"result", QJsonObject{{"type", "real"}, {"value", result.fullText()},
                                       {"display", result.display(int(digits))}}}};
    case Error::InvalidToken: return failure("INVALID_TOKEN", "Unsupported token.", index);
    case Error::TokenLimit: return failure("TOKEN_LIMIT", "Too many tokens.");
    case Error::DepthLimit: return failure("STACK_LIMIT", "Maximum stack depth is 32.", index);
    case Error::Underflow: return failure("STACK_UNDERFLOW", "Missing operand.", index);
    case Error::ResultCount: return failure("RESULT_COUNT", "Expected one final result.");
    case Error::Magnitude: return failure("MAGNITUDE_LIMIT", "Magnitude exceeds the limit.", index);
    case Error::Cancelled: return failure("CANCELLED", "Calculation cancelled.");
    case Error::Timeout: return timeoutResult();
    case Error::Arithmetic:
        if (result.arithmeticError() == Decimal::Error::DivisionByZero)
            return failure("DIVISION_BY_ZERO", "Division by zero.", index);
        return failure("DOMAIN_ERROR", "Operand outside the mathematical domain.", index);
    case Error::InvalidProfile: break;
    }
    return failure("INVALID_ARGUMENT", "Calculation unavailable.");
}
}
