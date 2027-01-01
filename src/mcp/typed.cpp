#include "typed.h"
#include "spectrum.h"
#include "decimal.h"

#include <QRegularExpression>
#include <utility>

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
        if (op["result"] != "fraction") op["storageDigits"] = 64;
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
                        "in", "yd", "lb", "kg", "g", "L", "mL", "gal", "J", "kJ", "kWh", "Wh",
                        "Pa", "kPa", "psi", "bar", "atm", "degC", "degF", "K", "deltaC", "deltaF", "deltaK"};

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
    auto conversion = operation("convert", "Convert compatible units including speed, pressure and temperature",
                                "source target", "quantity", {QJsonObject{{"value","65"},{"unit","mph"}}, speed, "convert"});
    conversion["keywords"] = QJsonArray::fromStringList(units);
    return tool("calculate_quantity",
        "RPN quantities. For convert push source then target of value 1. Use deltaC/F/K for differences. "
        "Multiply m/s by s with *. Up to 32 tokens, 64 digits per number.", 32, input, output,
        {conversion,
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

QJsonObject arraySchema(const QJsonObject &items, int max) {
    return {{"type", "array"}, {"minItems", 1}, {"maxItems", max}, {"items", items}};
}

QJsonObject realSchema() {
    return objectSchema({{"type", QJsonObject{{"const", "real"}}},
                         {"value", QJsonObject{{"type", "string"}}}});
}

QJsonObject real(const QString &value) {
    if (value.isEmpty()) return failure("MAGNITUDE_LIMIT", "Result out of range.");
    return success({{"type", "real"}, {"value", value}});
}

// Array operations accept a single postfix instruction. Resolve its arity
// before parsing the bounded cell arrays.
QJsonObject instruction(const QJsonArray &tokens, const QStringList &unary, const QStringList &binary) {
    if (tokens.isEmpty()) return failure("RESULT_COUNT", "Expected operands followed by an operation.");
    const auto key = tokens.last().toString();
    const int arity = binary.contains(key) ? 2 : unary.contains(key) ? 1 : 0;
    const int index = tokens.size() - 1;
    if (!arity) return failure("INVALID_TOKEN", "Expected a supported final operation.", index);
    if (index < arity) {
        auto out = failure("STACK_UNDERFLOW", "Missing array operand.", index);
        auto detail = out["error"].toObject();
        detail["available"] = index;
        detail["required"] = arity;
        out["error"] = detail;
        return out;
    }
    if (index != arity) return failure("RESULT_COUNT", "Unexpected extra operand.");
    return {};
}

bool row(const QJsonValue &input, int max, QStringList &values) {
    const auto cells = input.toArray();
    if (cells.isEmpty() || cells.size() > max) return false;
    for (const auto cell : cells) {
        auto text = cell.toString();
        if (!decimal(text)) return false;
        // The exact product path accepts base-ten strings without a leading plus.
        if (text.startsWith('+')) text.remove(0, 1);
        values.append(text);
    }
    return true;
}

QJsonArray combine(const QStringList &y, const QStringList &x, const QString &key) {
    QJsonArray values;
    for (int i = 0; i < y.size(); ++i)
        values.append(Decimal::calculate(key, x[i], y[i], 0).value);
    return values;
}

QJsonObject vectors(const QJsonArray &tokens, const std::atomic_bool &stop, QDeadlineTimer deadline) {
    const auto invalid = instruction(tokens, {"abs"}, {"dot","+","-"});
    if (!invalid.isEmpty()) return invalid;
    const auto key = tokens.last().toString();
    const int limit = key == "dot" ? 4096 : 1024;
    QStringList y, x;
    if (!row(tokens[0], limit, y)) return failure("INVALID_TOKEN", "Invalid vector or length.", 0);
    if (stop.load() || deadline.hasExpired()) return timeoutResult();
    if (key == "abs") {
        const auto norm = Decimal::vectorNorm(y);
        if (stop.load() || deadline.hasExpired()) return timeoutResult();
        return real(norm.value);
    }
    if (!row(tokens[1], limit, x)) return failure("INVALID_TOKEN", "Invalid vector or length.", 1);
    if (x.size() != y.size()) return failure("SHAPE_MISMATCH", "Expected equal lengths.", 2);
    if (key == "dot") return real(Decimal::dotProduct(y, x).decimal);
    return success({{"type","vector"},{"value",combine(y,x,key)}});
}

TypedTool vectorTool() {
    const QJsonArray v{"3", "4"};
    const auto output = objectSchema({{"type", QJsonObject{{"const","vector"}}},
        {"value", arraySchema(QJsonObject{{"type","string"}},1024)}});
    return tool("calculate_vector",
        "One vector then abs for length, or two equal vectors then + - or dot. "
        "1–1024 decimal strings, up to 4096 for dot. 64 KiB request limit.", 3,
        arraySchema(numberSchema(),4096), {{"oneOf",QJsonArray{realSchema(),output}}},
        {operation("abs", "Euclidean vector norm", "vector", "real", {v, "abs"}),
         operation("dot", "Vector dot product", "vector vector", "real", {v, QJsonArray{"1","2"}, "dot"}),
         operation("+", "Vector addition", "left right", "vector", {v,v,"+"}),
         operation("-", "Vector subtraction", "left right", "vector", {v,v,"-"})}, vectors);
}

using Matrix = QList<QStringList>;

#ifdef MCP_COMPLEX_PREVIEW
// Array coordinates stay paired in the order used by the exact decimal kernels.
const QString componentPattern = R"(^[+-]?[0-9]+(?:\.[0-9]+)?(?:[eE][+-]?[0-9]{1,3})?$)";
constexpr int componentLength = 72;

QJsonObject complexCellSchema() {
    const QJsonObject part{{"type", "string"}, {"pattern", componentPattern}, {"maxLength", componentLength}};
    return {{"oneOf", QJsonArray{part, objectSchema({{"real", part}, {"imaginary", part}})}}};
}

QJsonObject pairSchema(bool scalar = false) {
    const QJsonObject text{{"type", "string"}};
    QJsonObject fields{{"real", text}, {"imaginary", text}};
    if (scalar) fields.insert("type", QJsonObject{{"const", "complex"}});
    return objectSchema(fields);
}

bool component(const QJsonValue &input, QStringList &out) {
    static const QRegularExpression syntax(componentPattern.chopped(1) + "\\z");
    const QString token = input.toString();
    if (token.size() > componentLength || !syntax.match(token).hasMatch()) return false;
    const auto lower = token.toLower();
    if (qAbs(lower.section('e', 1).toInt()) > 128) return false;
    auto digits = lower.section('e', 0, 0);
    digits.remove('.').remove('+').remove('-');
    while (digits.startsWith('0')) digits.remove(0, 1);
    if (digits.size() > 64) return false;
    const auto parsed = Decimal::parse(lower);
    if (parsed.error != Decimal::Error::None || qAbs(parsed.value.section('e', 1).toInt()) > 128)
        return false;
    out.append(parsed.value);
    return true;
}

bool complexRow(const QJsonValue &input, int limit, QStringList &out) {
    const auto cells = input.toArray();
    if (cells.isEmpty() || cells.size() > limit) return false;
    for (const auto cell : cells) {
        if (cell.isString()) {
            if (!component(cell, out)) return false;
            out.append("0");
        } else {
            const auto parts = cell.toObject();
            if (parts.size() != 2 || !component(parts["real"], out) ||
                !component(parts["imaginary"], out)) return false;
        }
    }
    return true;
}

// A returned array must still fit the component grammar when reused.
bool reusable(const Decimal::ComplexResult &z) {
    return z.error == Decimal::Error::None && qAbs(z.real.section('e', 1).toInt()) <= 128
        && qAbs(z.imaginary.section('e', 1).toInt()) <= 128;
}

QJsonObject coordinates(const Decimal::ComplexResult &z) {
    return {{"real", z.real}, {"imaginary", z.imaginary}};
}

QJsonObject scalarPair(const Decimal::ComplexResult &z) {
    if (!reusable(z)) return failure("MAGNITUDE_LIMIT", "Complex result out of range.");
    auto pair = coordinates(z);
    pair.insert("type", "complex");
    return success(pair);
}

QJsonObject complexVectors(const QJsonArray &tokens, const std::atomic_bool &stop, QDeadlineTimer deadline) {
    const auto invalid = instruction(tokens, {"abs","conj"}, {"+","-","dot","cross"});
    if (!invalid.isEmpty()) return invalid;
    const auto key = tokens.last().toString();
    QStringList y, x;
    const int limit = key == "dot" ? 1024 : 256;
    if (stop.load() || deadline.hasExpired()) return timeoutResult();
    if (!complexRow(tokens[0], limit, y)) return failure("INVALID_TOKEN", "Invalid complex vector.", 0);
    if (tokens.size() == 3 && !complexRow(tokens[1], limit, x))
        return failure("INVALID_TOKEN", "Invalid complex vector.", 1);
    if ((!x.isEmpty() && x.size() != y.size()) || (key == "cross" && y.size() != 6))
        return failure("SHAPE_MISMATCH", "Equal lengths required. CROSS needs length 3.", 2);
    if (stop.load() || deadline.hasExpired()) return timeoutResult();
    if (key == "abs") {
        const auto norm = Decimal::vectorNorm(y);
        if (stop.load() || deadline.hasExpired()) return timeoutResult();
        return real(norm.value);
    }
    if (key == "dot") {
        const auto z = Decimal::complexDot(y, x);
        if (stop.load() || deadline.hasExpired()) return timeoutResult();
        return scalarPair(z);
    }
    QJsonArray values;
    for (int i = 0; i < y.size(); i += 2) {
        if (stop.load() || deadline.hasExpired()) return timeoutResult();
        Decimal::ComplexResult z;
        if (key == "cross") {
            const int j = (i + 2) % 6, k = (i + 4) % 6;
            z = Decimal::complexDot({y[j], y[j+1], y[k], y[k+1]}, {x[k], x[k+1], x[j], x[j+1]}, true);
        } else {
            const auto &rhs = x.isEmpty() ? y : x;
            z = Decimal::complexArithmetic(key, y[i], y[i+1], rhs[i], rhs[i+1]);
        }
        if (!reusable(z)) return failure("MAGNITUDE_LIMIT", "Component out of range.");
        values.append(coordinates(z));
    }
    return success({{"type","complex_vector"},{"value",values}});
}

TypedTool complexVectorTool() {
    const QJsonArray v{"3", QJsonObject{{"real","0"},{"imaginary","4"}}};
    const auto result = objectSchema({{"type", QJsonObject{{"const","complex_vector"}}},
                                      {"value", arraySchema(pairSchema(), 256)}});
    return tool("calculate_complex_vector",
        "Real strings or {real,imaginary} string pairs. 64 significant digits, exponent ±128. "
        "One operation. Length 1–256, dot up to 1024. Equal lengths. Dot is bilinear.", 3,
        arraySchema(complexCellSchema(),1024), {{"oneOf",QJsonArray{realSchema(),pairSchema(true),result}}},
        {operation("abs","Euclidean norm","vector","real",{v,"abs"}),
         operation("conj","Conjugate","vector","complex_vector",{v,"conj"}),
         operation("dot","Dot without conjugation","left right","complex",{v,v,"dot"}),
         operation("cross","3D cross product","left right","complex_vector",
                   {QJsonArray{"1","0","0"},QJsonArray{"0","1","0"},"cross"}),
         operation("+","Vector addition","left right","complex_vector",{v,v,"+"}),
         operation("-","Vector subtraction","left right","complex_vector",{v,v,"-"})}, complexVectors);
}

struct ComplexGrid {
    int rows = 0, columns = 0;
    QStringList data;

    bool read(const QJsonValue &input) {
        const auto lines = input.toArray();
        rows = lines.size();
        if (!rows || rows > 16) return false;
        columns = lines.first().toArray().size();
        for (const auto line : lines)
            if (line.toArray().size() != columns || !complexRow(line, 16, data)) return false;
        return true;
    }

    int offset(int i, int j) const { return 2 * (i * columns + j); }
};

QJsonObject matrixPairs(const QList<Decimal::ComplexResult> &values, int columns) {
    QJsonArray rows, row;
    for (const auto &z : values) {
        if (!reusable(z)) return failure("MAGNITUDE_LIMIT", "Component out of range.");
        row.append(coordinates(z));
        if (row.size() == columns) {
            rows.append(row);
            row = {};
        }
    }
    return success({{"type","complex_matrix"},{"value",rows}});
}

// Limit the entire real block (2m x 2n) before entering exact elimination.
// A solve accepts a single column b followed by the coefficient matrix A.
QJsonObject complexSolve(const QString &key, const ComplexGrid &y, const ComplexGrid &x,
                         const std::atomic_bool &stop, QDeadlineTimer deadline) {
    const bool solve = key == "/" || key == "lsq";
    const auto &a = solve ? x : y;
    const int op = solve ? 2 : 1;
    if (key != "lsq" && a.rows != a.columns)
        return failure("SHAPE_MISMATCH", "Expected a square coefficient matrix.", op);
    if (solve && (y.columns != 1 || y.rows != a.rows))
        return failure("SHAPE_MISMATCH", "Supply a matching right-hand column before A.", op);
    const int order = qMax(a.rows, a.columns);
    if (order > 4)
        return failure("WORK_LIMIT", "Complex elimination allows up to 4 rows and columns.", op);
    // Clearing decimal scales in the rational projection can grow each
    // column. Charge both sides, including the right-hand column.
    for (const auto *grid : {&y, &x}) {
        for (const auto &part : grid->data) {
            const int exponent = qAbs(part.section('e', 1).toInt());
            if (order * (64 + exponent) > 320)
                return failure("WORK_LIMIT", "Reduce the matrix dimensions or exponent range.", op);
        }
    }
    if (stop.load() || deadline.hasExpired()) return timeoutResult();
    const auto values = Decimal::complexSystem(key, a.data, a.columns, solve ? y.data : QStringList{});
    if (stop.load() || deadline.hasExpired()) return timeoutResult();
    if (values.isEmpty()) return failure("SINGULAR_MATRIX", "Singular coefficient matrix.", op);
    if (key == "det") return scalarPair(values.first());
    return matrixPairs(values, solve ? 1 : a.columns);
}

QJsonObject complexMatrices(const QJsonArray &tokens, const std::atomic_bool &stop, QDeadlineTimer deadline) {
    const auto invalid = instruction(tokens, {"conj","trn","det","inv"}, {"+","-","*","/","lsq"});
    if (!invalid.isEmpty()) return invalid;
    const auto key = tokens.last().toString();
    ComplexGrid y, x;
    if (stop.load() || deadline.hasExpired()) return timeoutResult();
    if (!y.read(tokens[0])) return failure("INVALID_TOKEN", "Expected rectangular complex matrix up to 16x16.", 0);
    if (tokens.size() == 3 && !x.read(tokens[1]))
        return failure("INVALID_TOKEN", "Expected rectangular complex matrix up to 16x16.", 1);
    if (key == "det" || key == "inv" || key == "/" || key == "lsq")
        return complexSolve(key, y, x, stop, deadline);
    const bool product = key == "*", transpose = key == "trn";
    if (product && y.columns != x.rows)
        return failure("SHAPE_MISMATCH", "Left columns must equal right rows.", 2);
    if (!product && x.rows && (x.rows != y.rows || x.columns != y.columns))
        return failure("SHAPE_MISMATCH", "Expected equal shapes.", 2);
    const int rows = transpose ? y.columns : y.rows;
    const int columns = transpose ? y.rows : product ? x.columns : y.columns;
    QList<Decimal::ComplexResult> result;
    for (int i = 0; i < rows; ++i) {
        const auto left = product ? y.data.mid(y.offset(i, 0), 2*y.columns) : QStringList{};
        for (int j = 0; j < columns; ++j) {
            if (stop.load() || deadline.hasExpired()) return timeoutResult();
            if (product) {
                QStringList right;
                for (int k = 0; k < x.rows; ++k) {
                    const int at = x.offset(k, j);
                    right << x.data[at] << x.data[at+1];
                }
                result.append(Decimal::complexDot(left, right));
            } else {
                const int at = transpose ? y.offset(j, i) : y.offset(i, j);
                const auto &b = x.rows ? x.data : y.data;
                result.append(Decimal::complexArithmetic(transpose ? "conj" : key,
                    y.data[at], y.data[at+1], b[at], b[at+1]));
            }
        }
    }
    return matrixPairs(result, columns);
}

TypedTool complexMatrixTool() {
    const QJsonArray a{QJsonArray{QJsonObject{{"real","1"},{"imaginary","2"}}, "3"}};
    const auto output = objectSchema({{"type", QJsonObject{{"const","complex_matrix"}}},
                                      {"value", arraySchema(arraySchema(pairSchema(),16),16)}});
    const QJsonArray square{QJsonArray{QJsonObject{{"real","1"},{"imaginary","1"}}, "2"},
                            QJsonArray{"3",QJsonObject{{"real","4"},{"imaginary","-1"}}}};
    const QJsonArray b{QJsonArray{QJsonObject{{"real","5"},{"imaginary","1"}}},
                       QJsonArray{QJsonObject{{"real","11"},{"imaginary","-2"}}}};
    return tool("calculate_complex_matrix",
        "Rectangular 1–16 rows and columns. Real strings or {real,imaginary} string pairs. "
        "64 significant digits, exponent ±128. One operation. TRN takes the adjoint. "
        "Det, inv, / and lsq up to 4x4. Solve with b column then A. "
        "Elimination: max dimension × (64 + max absolute stored exponent) ≤320.", 3,
        arraySchema(arraySchema(complexCellSchema(),16),16), {{"oneOf", QJsonArray{pairSchema(true),output}}},
        {operation("conj","Conjugate entries","matrix","complex_matrix",{a,"conj"}),
         operation("trn","Conjugate transpose","matrix","complex_matrix",{a,"trn"}),
         operation("+","Equal shape addition","left right","complex_matrix",{a,a,"+"}),
         operation("-","Equal shape subtraction","left right","complex_matrix",{a,a,"-"}),
         operation("*","Matrix product","left right","complex_matrix",
                   {a,QJsonArray{QJsonArray{"1"},QJsonArray{"2"}},"*"}),
         operation("det","Square determinant","matrix","complex",{square,"det"}),
         operation("inv","Square inverse","matrix","complex_matrix",{square,"inv"}),
         operation("/","Square solve A x = b","b A","complex_matrix",{b,square,"/"}),
         operation("lsq","Minimum-norm least squares","b A","complex_matrix",{b,square,"lsq"})}, complexMatrices);
}
#endif

TypedTool complexTool() {
    const auto literal = objectSchema({{"real", numberSchema()}, {"imaginary", numberSchema()}});
    const QJsonObject text{{"type","string"}};
    const auto result = objectSchema({{"type", QJsonObject{{"const","complex"}}},
                                      {"real", text}, {"imaginary", text}});
    static const QStringList keys{"+","-","*","/"};
    const QJsonObject a{{"real","3"},{"imaginary","4"}}, b{{"real","1"},{"imaginary","2"}};
    QJsonArray ops;
    for (const auto &key : keys)
        ops.append(operation(key, "Complex arithmetic " + key, "left right", "complex", {a,b,key}));
    return tool("calculate_complex", "Two rectangular complex numbers then + - * or /. Nonzero divisor.",
                3, literal, result, ops, [](const QJsonArray &tokens, const std::atomic_bool &, QDeadlineTimer) {
        const auto invalid = instruction(tokens, {}, keys);
        if (!invalid.isEmpty()) return invalid;
        QStringList parts;
        for (int i = 0; i < 2; ++i) {
            const auto z = tokens[i].toObject();
            if (z.size() != 2 || !row(QJsonArray{z["real"], z["imaginary"]}, 2, parts))
                return failure("INVALID_TOKEN", "Expected real and imaginary decimals.", i);
        }
        const auto z = Decimal::complexArithmetic(tokens.last().toString(), parts[0], parts[1], parts[2], parts[3]);
        if (z.error != Decimal::Error::None) return failure("DIVISION_BY_ZERO", "Zero complex divisor.", 2);
        return success({{"type","complex"}, {"real",z.real}, {"imaginary",z.imaginary}});
    });
}

TypedTool statisticsTool() {
    static const QStringList keys{"mean","median","var","sdev","utpn"};
    QJsonArray ops;
    for (const auto &key : keys)
        ops.append(operation(key, "Descriptive statistics " + key, "observations", "real",
                             {QJsonArray{"1","2","3"},key}));
    return tool("calculate_statistics", "One array of 1–1024 decimal strings then mean or median. "
                "Sample variance (var) and standard deviation (sdev) require at least two values. "
                "For normal upper tail use [mean,variance,x] then utpn, variance positive.",
                2, arraySchema(numberSchema(), 1024), realSchema(), ops,
                [](const QJsonArray &tokens, const std::atomic_bool &stop, QDeadlineTimer deadline) {
        const auto invalid = instruction(tokens, keys, {});
        if (!invalid.isEmpty()) return invalid;
        QStringList values;
        if (!row(tokens[0], 1024, values)) return failure("INVALID_TOKEN", "Expected 1–1024 decimals.", 0);
        const auto key = tokens.last().toString();
        if ((key == "var" || key == "sdev") && values.size() < 2)
            return failure("DOMAIN_ERROR", "Sample spread requires two values.", 1);
        if (stop.load() || deadline.hasExpired()) return timeoutResult();
        if (key == "utpn") {
            if (values.size() != 3 || !Decimal::compare(">", values[1], "0"))
                return failure("DOMAIN_ERROR", "Expected mean, positive variance and x.", 0);
            const auto result = Decimal::upperTail(key, values);
            if (result.error != Decimal::Error::None)
                return failure("MAGNITUDE_LIMIT", "Tail outside storage range.", 1);
            return real(result.value);
        }
        return real(Decimal::statistic(key, values).value);
    });
}

bool matrix(const QJsonValue &token, Matrix &out) {
    const auto rows = token.toArray();
    if (rows.isEmpty() || rows.size() > 64) return false;
    for (const auto item : rows) {
        QStringList cells;
        if (!row(item, 64, cells) || (!out.isEmpty() && cells.size() != out.first().size())) return false;
        out.append(cells);
    }
    return true;
}

QJsonObject eliminate(const Matrix &a, const Matrix &rhs, const QString &key) {
    const int n = a.size();
    if (a.first().size() != n || (!rhs.isEmpty() && (rhs.size() != n || rhs.first().size() != 1)))
        return failure("SHAPE_MISMATCH", "Expected square coefficients and one RHS column.");
    QStringList cells, values;
    int width = 0;
    for (const auto &row : a) cells += row;
    for (const auto &row : rhs) values += row;
    // With at most w digits per cell, clearing decimal denominators
    // needs at most 2w places per coefficient, even across mixed scales.
    for (const auto &v : cells + values)
        width = qMax(width, int(v.size() - v.startsWith('-') - v.contains('.')));
    if (n > 32 || n * width > 256)
        return failure("WORK_LIMIT", "Order <= 32 and order times maximum digits per cell <= 256.");
    const auto result = Decimal::linearSystem(key, cells, n, values);
    if (result.isEmpty()) return failure("SINGULAR_MATRIX", "No unique solution.");
    if (key == "det") return real(result.first().decimal);
    QJsonArray rows, row;
    for (const auto &v : result) {
        if (v.error != Decimal::Error::None || v.decimal.isEmpty())
            return failure("MAGNITUDE_LIMIT", "Matrix result out of range.");
        row.append(v.decimal);
        if (row.size() == (key == "inv" ? n : 1)) {
            rows.append(row);
            row = {};
        }
    }
    return success({{"type","matrix"},{"value",rows}});
}

QJsonObject matrices(const QJsonArray &tokens, const std::atomic_bool &stop, QDeadlineTimer deadline) {
    const auto invalid = instruction(tokens, {"det", "egvl", "inv"}, {"*","+","-","/"});
    if (!invalid.isEmpty()) return invalid;
    Matrix y, x;
    if (!matrix(tokens[0], y)) return failure("INVALID_TOKEN", "Expected rectangular decimal matrix up to 64x64.", 0);
    if (stop.load() || deadline.hasExpired()) return timeoutResult();
    const auto key = tokens.last().toString();
    if (key == "det" || key == "inv") return eliminate(y, {}, key);
    if (key == "egvl") {
        if (y.size() != y.first().size() || y.size() > 16)
            return failure("SHAPE_MISMATCH", "Expected square order up to 16.", 1);
        bool upper = true, lower = true;
        QJsonArray diagonal;
        for (int i = 0; i < y.size(); ++i) {
            diagonal.append(Decimal::parse(y[i][i]).value);
            for (int j = 0; j < y.size(); ++j) {
                if (i > j && !Decimal::compare("==",y[i][j],"0")) upper = false;
                if (i < j && !Decimal::compare("==",y[i][j],"0")) lower = false;
            }
        }
        if (upper || lower) return success({{"type","vector"},{"value",diagonal}});
        if (y.size() != 2) return failure("DOMAIN_ERROR", "Expected triangular or symmetric 2x2.", 1);
        if (!Decimal::compare("==", y[0][1], y[1][0]))
            return failure("DOMAIN_ERROR", "Expected a real symmetric matrix.", 1);
        // For a real symmetric pair, only a scalar multiple of I has
        // repeated roots. No iterative Schur sweep is reachable at n=2.
        const bool repeated = Decimal::compare("==", y[0][0], y[1][1]) &&
                              Decimal::compare("==", y[0][1], "0");
        const auto values = spectrum(Decimal::factor("egvl", y[0] + y[1], 2), repeated);
        if (values.isEmpty())
            return failure("UNRESOLVED_SPECTRUM", "Could not resolve both eigenvalues.", 1);
        return success({{"type", "vector"}, {"value", values}});

    }
    if (!matrix(tokens[1], x)) return failure("INVALID_TOKEN", "Expected rectangular decimal matrix up to 64x64.", 1);
    if (key == "/") return eliminate(x, y, key);
    if (key == "+" || key == "-") {
        if (x.size() != y.size() || x.first().size() != y.first().size())
            return failure("SHAPE_MISMATCH", "Expected equal shapes.", 2);
        QJsonArray rows;
        for (int i = 0; i < y.size(); ++i) {
            if (stop.load() || deadline.hasExpired()) return timeoutResult();
            rows.append(combine(y[i],x[i],key));
        }
        return success({{"type","matrix"},{"value",rows}});
    }
    if (y.first().size() != x.size())
        return failure("SHAPE_MISMATCH", "Left columns must equal right rows.", 2);

    if (y.size() * x.size() * x.first().size() > 32768)
        return failure("WORK_LIMIT", "Product exceeds 32768 terms.", 2);
    // Compute each row-column product exactly before rounding its sum.
    QJsonArray rows;
    for (const auto &left : std::as_const(y)) {
        QJsonArray cells;
        for (int j = 0; j < x.first().size(); ++j) {
            if (stop.load() || deadline.hasExpired()) return timeoutResult();
            QStringList column;
            for (const auto &right : std::as_const(x)) column.append(right[j]);
            const auto product = Decimal::dotProduct(left, column);
            if (product.error != Decimal::Error::None)
                return failure("MAGNITUDE_LIMIT", "Matrix element out of range.", 2);
            cells.append(product.decimal);
        }
        rows.append(cells);
    }
    return success({{"type", "matrix"}, {"value", rows}});
}

TypedTool matrixTool() {
    const auto input = arraySchema(arraySchema(numberSchema(), 64), 64);
    const auto output = objectSchema({{"type", QJsonObject{{"const", "matrix"}}},
        {"value", arraySchema(arraySchema(QJsonObject{{"type", "string"}}, 64), 64)}});
    const auto eigenvalues = arraySchema(QJsonObject{{"type", "string"}}, 16);
    const auto roots = objectSchema({{"type", QJsonObject{{"const", "vector"}}}, {"value", eigenvalues}});
    const QJsonObject results{{"oneOf", QJsonArray{realSchema(), output, roots}}};
    const QJsonArray m{QJsonArray{"1","2"}, QJsonArray{"3","4"}};
    return tool("calculate_matrix",
        "Decimal matrices up to 64x64. Equal shapes for + and -. Product * up to 32768 terms. "
        "Square det, inv or RHS column then coefficients then / for solve, order <=32 and "
        "order times maximum digits per cell <=256. egvl for symmetric 2x2 or triangular order <=16.", 3, input, results,
        {operation("egvl", "Unordered eigenvalues of a triangular or symmetric 2x2 matrix", "matrix", "vector",
                   {QJsonArray{QJsonArray{"2","1"}, QJsonArray{"1","2"}}, "egvl"}),
         operation("det", "Square determinant", "matrix", "real", {m, "det"}),
         operation("*", "Matrix product with matching inner dimensions", "left right", "matrix",
                   {m, m, "*"}),
         operation("+","Matrix addition","left right","matrix",{m,m,"+"}),
         operation("-","Matrix subtraction","left right","matrix",{m,m,"-"}),
         operation("inv","Matrix inverse","matrix","matrix",{m,"inv"}),
         operation("/","Solve A x = b","b A","matrix",
                   {QJsonArray{QJsonArray{"5"},QJsonArray{"11"}},m,"/"})}, matrices);
}
}

const QList<TypedTool> &typedTools() {
    static const QList<TypedTool> tools{quantityTool(), exactTool(), vectorTool(), matrixTool(), complexTool(), statisticsTool()
#ifdef MCP_COMPLEX_PREVIEW
        , complexVectorTool(), complexMatrixTool()
#endif
    };
    return tools;
}
}
