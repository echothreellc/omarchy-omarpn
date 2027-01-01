#include "pilot.h"

namespace Mcp::Pilot {
namespace {
bool arithmetic(const QJsonValue &v) {
    return v == "+" || v == "-" || v == "*" || v == "/";
}

QString domain(const QJsonArray &tokens) {
    if (tokens.isEmpty()) return {};
    const auto first = tokens.first();
    if (first.isObject()) {
        const auto obj = first.toObject();
        if (obj.contains("complex_matrix")) return "complex_matrix";
        if (obj.contains("complex_vector")) return "complex_vector";
        if (obj.contains("fraction")) return "exact";
        if (obj.contains("unit")) return "quantity";
        return "complex";
    }
    if (first.isArray()) {
        const auto values = first.toArray();
        if (!values.isEmpty() && values.first().isArray()) return "matrix";
        for (const auto &tool : typedTools()) {
            if (tool.schema["name"] != "calculate_statistics") continue;
            for (const auto op : tool.operations)
                if (op.toObject()["token"] == tokens.last()) return "statistics";
        }
        return "vector";
    }
    return {};
}
}

QJsonArray tools(QJsonArray descriptions) {
    auto calc = descriptions.first().toObject();
    auto input = calc["inputSchema"].toObject();
    auto props = input["properties"].toObject();
    auto tokens = props["tokens"].toObject();
    auto scalar = tokens["items"].toObject();
    auto alternatives = scalar["oneOf"].toArray();
    auto ops = alternatives.first()["enum"].toArray();
    QJsonArray items, outputs{calc["outputSchema"]};
    QString text = "Typed RPN. Use one domain per call. Wrap each exact operand as {\"fraction\":\"1/3\"}. "
                   "Only scalar calls take angleUnit or significantDigits. Use separate calls across domains. ";
    text += calc["description"].toString();
    for (const auto &t : typedTools()) {
        const auto name = t.schema["name"].toString();
        const auto variants = t.schema["inputSchema"]["properties"]["tokens"]["items"]["oneOf"].toArray();
        auto literal = variants.first().toObject();
        if (name == "calculate_exact")
            literal = {{"type", "object"}, {"required", QJsonArray{"fraction"}},
                       {"additionalProperties", false}, {"properties", QJsonObject{{"fraction", literal}}}};
        if (name.startsWith("calculate_complex_")) {
            const auto field = name.mid(10);
            text += " Wrap each " + field + " operand in an object keyed by " + field + ". ";
            literal = {{"type", "object"}, {"required", QJsonArray{field}},
                       {"additionalProperties", false}, {"properties", QJsonObject{{field, literal}}}};
        }
        // Statistics use the vector literal shape with a stricter execution limit.
        if (name != "calculate_statistics") items.append(literal);
        for (const auto op : t.operations)
            if (!ops.contains(op.toObject()["token"])) ops.append(op.toObject()["token"]);
        outputs.append(t.schema["outputSchema"]);
        text += " " + t.schema["description"].toString();
    }
    alternatives[0] = QJsonObject{{"enum", ops}};
    scalar["oneOf"] = alternatives;
    items.prepend(scalar);
    tokens["items"] = QJsonObject{{"oneOf", items}};
    props["tokens"] = tokens;
    input["properties"] = props;
    calc["description"] = text;
    calc["inputSchema"] = input;
    calc["outputSchema"] = QJsonObject{{"type", "object"}, {"anyOf", outputs}};
    return {calc, descriptions.at(1)};
}

QJsonObject operation(QJsonObject entry) {
    const auto tool = entry["tool"].toString();
    entry["tool"] = "calculate_rpn";
    entry["domain"] = tool == "calculate_rpn" ? "scalar" : tool.mid(10);
    auto keywords = entry["keywords"].toArray();
    keywords.append(entry["domain"]);
    entry["keywords"] = keywords;
    if (tool.startsWith("calculate_complex_")) {
        auto example = entry["example"].toArray();
        for (int i = 0; i + 1 < example.size(); ++i)
            example[i] = QJsonObject{{tool.mid(10), example.at(i)}};
        entry["example"] = example;
    }
    if (tool == "calculate_exact") {
        QJsonArray example;
        for (const auto token : entry["example"].toArray()) {
            if (arithmetic(token)) example.append(token);
            else example.append(QJsonObject{{"fraction", token}});
        }
        entry["example"] = example;
    }
    return entry;
}

QJsonObject evaluate(const QJsonObject &arguments, const std::atomic_bool &cancelled, QDeadlineTimer deadline) {
    auto tokens = arguments["tokens"].toArray();
    const auto kind = domain(tokens);
    if (kind.isEmpty()) return calculate(arguments, cancelled, deadline);
    if (arguments.size() != 1) return failure("INVALID_ARGUMENT", "Typed calls take only tokens.");
    for (const auto &tool : typedTools()) {
        if (tool.schema["name"] != "calculate_" + kind) continue;
        if (tokens.size() > tool.schema["inputSchema"]["properties"]["tokens"]["maxItems"].toInt())
            return failure("TOKEN_LIMIT", "Too many tokens.");
        if (kind.startsWith("complex_")) {
            for (int i = 0; i + 1 < tokens.size(); ++i) {
                const auto obj = tokens.at(i).toObject();
                if (obj.size() != 1 || !obj[kind].isArray())
                    return failure("INVALID_TOKEN", "Wrap each complex array in its domain object.", i);
                tokens[i] = obj[kind];
            }
        }
        if (kind == "exact") {
            for (int i = 0; i < tokens.size(); ++i) {
                if (arithmetic(tokens[i])) continue;
                const auto obj = tokens[i].toObject();
                const auto value = obj["fraction"];
                if (obj.size() != 1 || !value.isString() || arithmetic(value))
                    return failure("INVALID_TOKEN", "Wrap each exact operand in a fraction object.", i);
                tokens[i] = value;
            }
        }
        return tool.evaluate(tokens, cancelled, deadline);
    }
    return failure("INVALID_ARGUMENT", "Unsupported operand.");
}
}
