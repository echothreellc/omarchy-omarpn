#include "calculate.h"
#include "restricted.h"
#include "typed.h"
#ifdef MCP_PILOT
#include "pilot.h"
#endif

#include <QFile>
#include <QJsonArray>
#include <QJsonDocument>
#include <QScopeGuard>
#include <cmath>
#include <mpfr.h>

namespace Mcp {
static QJsonObject toolDescription() {
    static const auto description = [] {
        QFile schema(":/mcp/calculate.json");
        if (!schema.open(QIODevice::ReadOnly)) return QJsonObject{};
        return QJsonDocument::fromJson(schema.readAll()).object();
    }();
    return description;
}

QJsonObject failure(const char *code, const char *message, int index) {
    QJsonObject error{{"code", code}, {"message", message}};
    if (index >= 0) error.insert("tokenIndex", index);
    return {{"ok", false}, {"error", error}};
}

QJsonObject timeoutResult() {
    return failure("TIMEOUT", "Calculation deadline exceeded.");
}

QJsonObject calculate(const QJsonObject &arguments, const std::atomic_bool &cancelled,
                      QDeadlineTimer deadline) {
    using namespace Restricted;
    const auto precision = arguments.value("significantDigits");
    const auto angle = arguments.value("angleUnit");
    static const QMap<QString, unsigned long> turns{{"deg", 360}, {"rad", 0}, {"grad", 400}};
    if (!angle.isUndefined() && !turns.contains(angle.toString()))
        return failure("INVALID_ARGUMENT", "Choose deg, rad or grad.");
    if (!arguments.value("tokens").isArray() ||
        arguments.size() != 1 + int(!precision.isUndefined()) + int(!angle.isUndefined()))
        return failure("INVALID_ARGUMENT", "Expected tokens and optional significantDigits or angleUnit.");
    const double digits = precision.isUndefined() ? 10 : precision.toDouble();
    if (!precision.isUndefined() && (!precision.isDouble() || digits != std::trunc(digits)))
        return failure("INVALID_ARGUMENT", "significantDigits must be an integer.");
    if (digits < 1 || digits > 64)
        return failure("UNSUPPORTED_PRECISION", "Choose 1 to 64 significant digits.");

    const auto input = arguments.value("tokens").toArray();
    if (input.size() > 1024) return failure("TOKEN_LIMIT", "At most 1024 tokens are supported.");
    QStringList tokens;
    for (const auto &item : input) {
        if (!item.isString()) return failure("INVALID_ARGUMENT", "Expected a string token.", tokens.size());
        const auto text = item.toString();
        if (angle.isUndefined() && (text == "sin" || text == "cos" || text == "tan" ||
                                    text == "asin" || text == "acos" || text == "atan"))
            return failure("INVALID_ARGUMENT", "Trigonometry requires angleUnit.", tokens.size());
        tokens.append(text);
    }
    const auto result = Calculation::evaluate(Profile::MCP, tokens,
                                              [&] { return cancelled.load(); }, deadline, {}, turns.value(angle.toString(), 360));
    const auto index = result.errorIndex();
    switch (result.error()) {
    case Error::None:
        return {{"ok", true}, {"storageDigits", 64},
                {"result", QJsonObject{{"type", "real"}, {"value", result.fullText()},
                                       {"display", result.display(int(digits))}}}};
    case Error::InvalidToken: return failure("INVALID_TOKEN", "Unsupported token.", index);
    case Error::TokenLimit: return failure("TOKEN_LIMIT", "Too many tokens.");
    case Error::WorkLimit: return failure("WORK_LIMIT", "Cumulative work exceeds 4096.", index);
    case Error::DepthLimit: return failure("STACK_LIMIT", "Maximum stack depth is 100.", index);
    case Error::Underflow: {
        auto out = failure("STACK_UNDERFLOW", "Missing operand.", index);
        auto detail = out["error"].toObject();
        for (const auto &op : catalog(Profile::MCP))
            if (op.token == result.errorToken()) detail["required"] = int(op.operands.size());
        detail["available"] = result.resultCount();
        out["error"] = detail;
        return out;
    }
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

#ifndef MCP_PILOT
static QJsonObject expressionTool(Backend::Syntax syntax) {
    const bool fun = syntax == Backend::Syntax::Functional;
    auto tool = toolDescription();
    tool["name"] = fun ? "calculate_functional" : "calculate_algebraic";
    const QString usage = fun
        ? "Evaluate Sqrt[3^2+4^2], Power[2,3] or Log[base,value]. Use Pi, E and case-sensitive calls. "
          "Set angleUnit to rad for trigonometry. "
        : "Evaluate sqrt(3^2+4^2). Use lowercase calls, pi, euler and logx(value,base). "
          "Set angleUnit for trigonometry. ";
    tool["description"] = usage + "Use explicit multiplication, ^ for powers and decimal literals. "
        "No variables. Maximum 4096 UTF-8 bytes, 1024 compiled tokens and 4096 work units.";
    auto input = tool["inputSchema"].toObject();
    auto props = input["properties"].toObject();
    props.remove("tokens");
    if (fun) props["angleUnit"] = QJsonObject{{"enum", QJsonArray{"rad"}}};
    props["expression"] = QJsonObject{{"type", "string"}, {"minLength", 1}, {"maxLength", 4096}};
    input["properties"] = props;
    input["required"] = QJsonArray{"expression"};
    tool["inputSchema"] = input;
    return tool;
}

static QJsonObject expressionCall(Backend::Syntax syntax, QJsonObject args,
                                  const std::atomic_bool &cancelled, QDeadlineTimer deadline) {
    if (syntax == Backend::Syntax::Functional && args.contains("angleUnit") && args["angleUnit"] != "rad")
        return failure("INVALID_ARGUMENT", "Functional calls use radians.");
    const auto source = args.take("expression").toString();
    if (source.isEmpty() || source.toUtf8().size() > 4096 || args.contains("tokens"))
        return failure("INVALID_ARGUMENT", "Expected one expression of up to 4096 UTF-8 bytes.");
    const auto tokens = Backend::expressionTokens(source, syntax);
    if (tokens.isEmpty()) return failure("INVALID_ARGUMENT", "Invalid expression.");
    args["tokens"] = QJsonArray::fromStringList(tokens);
    return calculate(args, cancelled, deadline);
}
#endif

const QJsonArray &tools() {
    static const auto descriptions = [] {
        QJsonArray result{toolDescription(), QJsonObject{
            {"name", "list_operations"},
            {"description", "Find enabled RPN operations by token or topic. Omit query to list all."},
            {"annotations", QJsonObject{{"readOnlyHint", true}, {"openWorldHint", false}}},
            {"inputSchema", QJsonObject{{"type", "object"}, {"additionalProperties", false},
                {"properties", QJsonObject{{"query", QJsonObject{{"type", "string"}, {"maxLength", 64}}}}}}}
        }};
        for (const auto &tool : typedTools()) result.append(tool.schema);
#ifdef MCP_PILOT
        return Pilot::tools(result);
#else
        auto discovery = result.at(1).toObject();
        discovery["description"] = "Find operations by token or topic and compare RPN, algebraic and functional scalar inputs. Omit query to list all.";
        result[1] = discovery;
        result.append(expressionTool(Backend::Syntax::Algebraic));
        result.append(expressionTool(Backend::Syntax::Functional));
        return result;
#endif
    }();
    return descriptions;
}

static QJsonArray operations() {
    QJsonArray entries;
    for (const auto &op : Restricted::catalog(Restricted::Profile::MCP)) {
        QString limit = "Real operands and result. Stored exponent magnitude <= 256.";
        if (op.token == "^") limit = "Absolute exponent <= 4096. Real results only.";
        if (op.token == "ln" || op.token == "log") limit = "x > 0";
        if (op.token == "/") limit = "x != 0";
        if (op.token == "sqrt") limit = "x >= 0";
        if (op.angular) limit = "Set angleUnit to deg, rad or grad. Example uses deg. Exclude poles.";
        if (op.token == "asin" || op.token == "acos") limit += " |x| <= 1.";
        if (op.token == "fact") limit = "Integer 0..150, subject to stored exponent limit 256.";
        if (op.token == "perm" || op.token == "comb") limit = "Integers 0 <= x <= y <= 150. Rounded real.";
        if (op.token == "root") limit = "Real root, 0.0001 <= |x| <= 4096.";
        if (op.token == "logx") limit = "y > 0, x > 0 and x != 1.";
        if (op.token == "inv") limit = "x != 0";
        if (op.token == "acosh") limit = "x >= 1";
        if (op.token == "atanh") limit = "|x| < 1";
        if (op.token == "exp" || op.token == "ten" || op.token == "cosh" || op.token == "sinh")
            limit = "|x| <= 4096 and stored exponent magnitude <= 256.";
        auto keywords = op.aliases;
        if (op.angular) keywords << "trigonometry" << "angle";
        if (op.operands.isEmpty()) keywords << "constant";
        QJsonObject entry{{"tool", "calculate_rpn"}, {"token", op.token}, {"description", op.description},
                          {"inputs", op.inputs().trimmed()}, {"result", "real"}, {"limits", limit},
                          {"example", QJsonArray::fromStringList(op.example)},
                          {"storageDigits", 64}, {"keywords", QJsonArray::fromStringList(keywords)}};
        entries.append(entry);
    }
    for (const auto &tool : typedTools())
        for (const auto op : tool.operations) entries.append(op);
#ifdef MCP_PILOT
    for (int i = 0; i < entries.size(); ++i) entries[i] = Pilot::operation(entries.at(i).toObject());
#endif
    return entries;
}

QJsonObject executeTool(const QString &name, const QJsonObject &arguments,
                        const std::atomic_bool &cancelled, QDeadlineTimer deadline) {
    // Qt pool threads can retire independently. Release only this worker's
    // MPFR caches, including after cancellation and domain errors.
    const auto cleanup = qScopeGuard([] { mpfr_free_cache2(MPFR_FREE_LOCAL_CACHE); });
#ifdef MCP_PILOT
    if (name == "calculate_rpn") return Pilot::evaluate(arguments, cancelled, deadline);
#else
    if (name == "calculate_rpn") return calculate(arguments, cancelled, deadline);
    if (name == "calculate_algebraic") return expressionCall(Backend::Syntax::Algebraic, arguments, cancelled, deadline);
    if (name == "calculate_functional") return expressionCall(Backend::Syntax::Functional, arguments, cancelled, deadline);
    for (const auto &tool : typedTools()) {
        if (name != tool.schema["name"]) continue;
        if (arguments.size() != 1 || !arguments["tokens"].isArray())
            return failure("INVALID_ARGUMENT", "Expected only a tokens array.");
        const auto tokens = arguments["tokens"].toArray();
        const auto limit = tool.schema["inputSchema"]["properties"]["tokens"]["maxItems"].toInt();
        if (tokens.size() > limit) return failure("TOKEN_LIMIT", "Too many tokens.");
        return tool.evaluate(tokens, cancelled, deadline);
    }
#endif
    if (name != "list_operations") return failure("INVALID_ARGUMENT", "Unknown tool.");
    const auto query = arguments.value("query");
    if (!arguments.isEmpty() && (arguments.size() != 1 || !query.isString() || query.toString().size() > 64))
        return failure("INVALID_ARGUMENT", "Expected optional query up to 64 characters.");
    static const auto catalog = operations();
    QJsonArray matches;
    const auto term = query.toString().trimmed();
    for (const auto item : catalog) {
        const auto op = item.toObject();
        const auto text = op["tool"].toString() + " " + op["description"].toString() + " "
                        + op["keywords"].toVariant().toStringList().join(' ');
        if (term == op["token"].toString() || text.contains(term, Qt::CaseInsensitive))
            matches.append(op);
    }
    QJsonObject reply{{"ok", true}, {"operations", matches}};
#ifndef MCP_PILOT
    reply["notations"] = QJsonArray{
        QJsonObject{{"tool", "calculate_rpn"}, {"use", "Use postfix tokens for explicit stack order."},
                    {"arguments", QJsonObject{{"tokens", QJsonArray{"25", "sqrt"}}}}},
        QJsonObject{{"tool", "calculate_algebraic"}, {"use", "Use infix arithmetic and parenthesized calls. Write multiplication explicitly."},
                    {"arguments", QJsonObject{{"expression", "sqrt(25)"}}}},
        QJsonObject{{"tool", "calculate_functional"}, {"use", "Use case-sensitive bracketed calls. For trigonometry set angleUnit to rad."},
                    {"arguments", QJsonObject{{"expression", "Sqrt[25]"}}}}
    };
#endif
    return reply;
}
}
