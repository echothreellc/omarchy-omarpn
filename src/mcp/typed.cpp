#include "typed.h"
#include "decimal.h"

#include <QRegularExpression>

namespace Mcp {
namespace {
const QString numberPattern = R"(^[+-]?[0-9]+(?:\.[0-9]+)?$)";

bool decimal(const QString &s) {
    static const QRegularExpression pattern(numberPattern.left(numberPattern.size()-1) + "\\z");
    return s.size() <= 66 && s.size() - s.contains('.') - s.startsWith('-') - s.startsWith('+') <= 64
        && pattern.match(s).hasMatch();
}

QJsonObject numberSchema() {
    return {{"type", "string"}, {"pattern", numberPattern}, {"maxLength", 66}};
}

QJsonObject objectSchema(const QJsonObject &fields) {
    return {{"type", "object"}, {"required", QJsonArray::fromStringList(fields.keys())},
            {"additionalProperties", false}, {"properties", fields}};
}

QJsonObject operation(QString token, QString description, QString inputs, QString result, QJsonArray example) {
    return {{"token", token}, {"description", description}, {"inputs", inputs},
            {"result", result}, {"example", example}};
}

TypedTool tool(QString name, QString description, int count, QJsonObject literal,
               QJsonObject result, QJsonArray operations, decltype(TypedTool::evaluate) evaluate) {
    QJsonArray operators;
    for (int i = 0; i < operations.size(); ++i) {
        auto op = operations[i].toObject();
        operators.append(op["token"]);
        op["tool"] = name;
        op["limits"] = description;
        operations[i] = op;
    }
    const QJsonObject item{{"oneOf", QJsonArray{literal, QJsonObject{{"enum", operators}}}}};
    const QJsonObject tokens{{"type", "array"}, {"items", item}, {"minItems", 1}, {"maxItems", count}};
    const auto success = objectSchema({{"ok", QJsonObject{{"const", true}}}, {"result", result}});
    const auto refusal = objectSchema({{"ok", QJsonObject{{"const", false}}},
                                       {"error", QJsonObject{{"type", "object"}}}});
    return {{{"name", name}, {"description", description},
             {"annotations", QJsonObject{{"readOnlyHint", true}, {"openWorldHint", false}}},
             {"inputSchema", objectSchema({{"tokens", tokens}})},
             {"outputSchema", QJsonObject{{"type", "object"}, {"oneOf", QJsonArray{success, refusal}}}}},
            operations, evaluate};
}

QJsonObject success(const QJsonObject &result) {
    return {{"ok", true}, {"result", result}};
}

// Structural pass for binary RPN. Never execute a valid prefix of invalid input.
template<class Literal>
QJsonObject validate(const QJsonArray &tokens, const QStringList &operators, Literal literal) {
    int depth = 0;
    for (int i = 0; i < tokens.size(); ++i) {
        const auto token = tokens.at(i);
        if (operators.contains(token.toString())) {
            if (depth < 2) {
                auto error = failure("STACK_UNDERFLOW", "Expected two operands.", i);
                auto fields = error["error"].toObject();
                fields["available"] = depth;
                fields["required"] = 2;
                error["error"] = fields;
                return error;
            }
            --depth;
        } else if (literal(token)) ++depth;
        else return failure("INVALID_TOKEN", "Invalid operand or operation.", i);
    }
    if (depth != 1) return failure("RESULT_COUNT", "Expected one result.");
    return {};
}

const QStringList units{"mph", "m/s", "km/hr", "m", "km", "cm", "ft", "mi", "s", "min", "hr",
                        "Pa", "kPa", "psi", "degC", "degF", "K", "deltaC", "deltaF", "deltaK"};

QString scale(const QString &unit) {
    // Temperature differences have no offset. Rankine and Fahrenheit
    // have equal step sizes, as do Kelvin and Celsius.
    if (unit == "deltaF") return "degR";
    if (unit.startsWith("delta")) return "K";
    return unit;
}

QJsonObject quantities(const QJsonArray &tokens, const std::atomic_bool &stop, QDeadlineTimer deadline) {
    const auto invalid = validate(tokens, {"convert", "*"}, [](const QJsonValue &token) {
        const auto obj = token.toObject();
        return obj.size() == 2 && decimal(obj["value"].toString()) && units.contains(obj["unit"].toString());
    });
    if (!invalid.isEmpty()) return invalid;
    struct Value { QString number, unit; };
    QList<Value> stack;
    for (int i = 0; i < tokens.size(); ++i) {
        if (stop.load() || deadline.hasExpired()) return timeoutResult();
        const auto token = tokens.at(i);
        if (token.isObject()) {
            const auto obj = token.toObject();
            const auto number = Decimal::parse(obj["value"].toString()).value;
            const auto unit = obj["unit"].toString();
            if (unit == "degC" || unit == "degF" || unit == "K") {
                const auto kelvin = Decimal::quantity("convert", "1", "K", number, unit);
                if (kelvin.number.value.startsWith('-'))
                    return failure("DOMAIN_ERROR", "Below absolute zero.", i);
            }
            stack.append({number, unit});
            continue;
        }
        const auto x = stack.takeLast(), y = stack.takeLast();
        const bool convert = token == "convert";
        if (convert && x.number != "1")
            return failure("INVALID_ARGUMENT", "Conversion target must have value 1.", i);
        if (x.unit.startsWith("delta") != y.unit.startsWith("delta") ||
            (!convert && !((x.unit == "s" && y.unit == "m/s") || (x.unit == "m/s" && y.unit == "s"))))
            return failure("INCOMPATIBLE_UNITS", "Unsupported unit combination.", i);
        const auto result = Decimal::quantity(token.toString(), x.number, scale(x.unit), y.number, scale(y.unit));
        if (result.number.error != Decimal::Error::None)
            return failure("INCOMPATIBLE_UNITS", "Expected compatible units.", i);
        stack.append({result.number.value, convert ? x.unit : result.unit});
    }
    return success({{"type", "quantity"}, {"value", stack.first().number}, {"unit", stack.first().unit}});
}

TypedTool quantityTool() {
    const QJsonObject unit{{"enum", QJsonArray::fromStringList(units)}};
    const auto input = objectSchema({{"value", numberSchema()}, {"unit", unit}});
    const auto output = objectSchema({{"value", QJsonObject{{"type", "string"}}}, {"unit", unit},
                                      {"type", QJsonObject{{"const", "quantity"}}}});
    const QJsonObject speed{{"value", "1"}, {"unit", "m/s"}};
    return tool("calculate_quantity",
        "RPN quantities. For convert push source then target of value 1. Use deltaC/F/K for differences. "
        "Multiply m/s by s with *. Up to 32 tokens, 64 digits per number.", 32, input, output,
        {operation("convert", "Convert compatible units including speed, pressure and temperature",
                   "source target", "quantity", {QJsonObject{{"value","65"},{"unit","mph"}}, speed, "convert"}),
         operation("*", "Distance from speed and time", "speed time", "quantity",
                   {speed, QJsonObject{{"value","12"},{"unit","s"}}, "*"})}, quantities);
}

const QString rationalPattern = R"(^[+-]?[0-9]{1,64}(?:/[1-9][0-9]{0,63})?$)";

QJsonObject exact(const QJsonArray &tokens, const std::atomic_bool &stop, QDeadlineTimer deadline) {
    static const QRegularExpression rational(rationalPattern.chopped(1) + "\\z");
    const QStringList ops{"+", "-", "*", "/"};
    const auto invalid = validate(tokens, ops, [](const QJsonValue &token) {
        return rational.match(token.toString()).hasMatch();
    });
    if (!invalid.isEmpty()) return invalid;

    // Retain only reduced labels between operations. Never parse a rounded
    // decimal approximation back into a rational.
    QStringList stack;
    for (int i = 0; i < tokens.size(); ++i) {
        if (stop.load() || deadline.hasExpired()) return timeoutResult();
        const auto token = tokens.at(i).toString();
        Decimal::Fraction result;
        if (ops.contains(token)) {
            const auto x = stack.takeLast();
            result = Decimal::fractionOperation(token, x, stack.takeLast());
        } else result = Decimal::parseFraction(token);
        if (result.error == Decimal::Error::DivisionByZero)
            return failure("DIVISION_BY_ZERO", "Division by zero.", i);
        if (result.error != Decimal::Error::None || result.label.isEmpty())
            return failure("MAGNITUDE_LIMIT", "Reduced component exceeds 256 digits.", i);
        stack.append(result.label);
    }
    const auto &label = stack.first();
    return success({{"type", "fraction"}, {"numerator", label.section('/', 0, 0)},
                    {"denominator", label.contains('/') ? label.section('/', 1) : "1"}});
}

TypedTool exactTool() {
    const QJsonObject literal{{"type","string"}, {"pattern", rationalPattern}};
    const auto output = objectSchema({{"type", QJsonObject{{"const", "fraction"}}},
        {"numerator", QJsonObject{{"type", "string"}, {"pattern", "^-?[0-9]{1,256}$"}}},
        {"denominator", QJsonObject{{"type", "string"}, {"pattern", "^[1-9][0-9]{0,255}$"}}}});
    return tool("calculate_exact",
        "Exact RPN with integers or p/q, positive denominators and + - * /. At most 32 tokens. "
        "64 digits per input component, 256 per reduced component.", 32, literal, output,
        {operation("+", "Add fractions", "y x", "fraction", {"1/3","1/2","+"}),
         operation("-", "Subtract x from y", "y x", "fraction", {"1","1/2","-"}),
         operation("*", "Multiply fractions", "y x", "fraction", {"1/2","3","*"}),
         operation("/", "Divide y by nonzero x", "y x", "fraction", {"2/3","4","/"})}, exact);
}
}

const QList<TypedTool> &typedTools() {
    static const QList<TypedTool> tools{quantityTool(), exactTool()};
    return tools;
}
}
