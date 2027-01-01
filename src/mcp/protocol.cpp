#include "budgets.h"
#include "protocol.h"
#include "calculate.h"

#include <QJsonArray>
#include <QJsonDocument>
#include <QJsonObject>
#include <QStringDecoder>
#include <simdjson.h>

namespace Mcp {
namespace {
constexpr auto version = "2026-07-28";
constexpr auto protocolKey = "io.modelcontextprotocol/protocolVersion";
constexpr auto capabilitiesKey = "io.modelcontextprotocol/clientCapabilities";
constexpr auto clientKey = "io.modelcontextprotocol/clientInfo";
constexpr unsigned maxDepth = 12;

using namespace simdjson::ondemand;
struct InvalidRequest {};

QString decode(std::string_view text) {
    // A BOM inside a JSON string is data, including in keys and identifiers.
    QStringDecoder utf8(QStringDecoder::Utf8, QStringDecoder::Flag::ConvertInitialBom);
    return utf8(QByteArrayView(text.data(), text.size()));
}

QJsonValue readValue(value item, unsigned depth, bool id = false);

QJsonObject readObject(object fields, unsigned depth) {
    QJsonObject result;
    for (auto field : fields) {
        const auto key = decode(field.unescaped_key().value());
        if (result.contains(key)) throw InvalidRequest{};
        result.insert(key, readValue(field.value().value(), depth, depth == 1 && key == "id"));
    }
    return result;
}

QJsonValue readValue(value item, unsigned depth, bool id) {
    const auto type = item.type().value();
    if (id && type != json_type::string && type != json_type::number) throw InvalidRequest{};
    switch (type) {
    case json_type::object:
        if (depth >= maxDepth) throw InvalidRequest{};
        return readObject(item.get_object().value(), depth + 1);
    case json_type::array: {
        if (depth >= maxDepth) throw InvalidRequest{};
        QJsonArray result;
        for (auto child : item.get_array()) result.append(readValue(child.value(), depth + 1));
        return result;
    }
    case json_type::string: {
        const auto text = item.get_string().value();
        if (id && text.size() > 128) throw InvalidRequest{};
        return decode(text);
    }
    case json_type::number: {
        auto n = item.get_number().value();
        if (n.is_int64()) return qint64(n.get_int64());
        if (id || !n.is_double()) throw InvalidRequest{};
        return n.get_double();
    }
    case json_type::boolean: return item.get_bool().value();
    case json_type::null:
        if (item.is_null().value()) return QJsonValue::Null;
        break;
    default: break;
    }
    throw InvalidRequest{};
}

QJsonObject parse(const QByteArray &body) {
    // Copy once into padded storage. No parser views escape this scope.
    parser reader;
    if (body.size() > requestBytes || reader.allocate(requestBytes, maxDepth + 2)) throw InvalidRequest{};
    const simdjson::padded_string bytes(body.constData(), body.size());
    auto doc = reader.iterate(bytes).value();
    if (doc.type().value() != json_type::object) throw InvalidRequest{};
    const auto result = readObject(doc.get_object().value(), 1);
    if (!doc.at_end()) throw simdjson::simdjson_error(simdjson::TRAILING_CONTENT);
    return result;
}

Response error(int code, const QString &message, QJsonValue id = QJsonValue::Undefined,
               const QJsonObject &data = {}) {
    QJsonObject details{{"code", code}, {"message", message}};
    if (!data.isEmpty()) details.insert("data", data);
    QJsonObject envelope{{"jsonrpc", "2.0"}, {"error", details}};
    if (!id.isUndefined()) envelope.insert("id", id);
    return {code == -32601 ? 404 : 400, QJsonDocument(envelope).toJson(QJsonDocument::Compact)};
}

bool plain(const QByteArray &text) {
    if (text.isEmpty()) return false;
    for (unsigned char c : text)
        if (c < 32 || c > 126) return false;
    return true;
}

bool matchesName(const QByteArray &header, const QJsonValue &source) {
    if (!source.isString() || !plain(header)) return false;
    const auto expected = source.toString().toUtf8();
    if (header.startsWith("=?base64?") && header.endsWith("?="))
        return header == "=?base64?" + expected.toBase64() + "?=";
    return header == expected;
}

Response toolResult(const QString &name, const QJsonValue &id, QJsonObject result, const QJsonObject &content,
                    const QJsonObject &arguments, bool trace) {
    const auto tokens = arguments.value("tokens").toArray();
    Activity activity{"tools/call"};
    activity.tool = name.toLatin1();
    activity.tokens = tokens.size();
    if (!content.value("ok").toBool()) {
        activity.code = content.value("error").toObject().value("code").toString().toLatin1();
    } else if (trace && name == "calculate_rpn") {
        // Only the reviewed decimal grammar can reach this branch. Never
        // include an unvalidated prefix, rejected token or extra argument.
        for (const auto &token : tokens) {
            const auto text = token.toString().toLatin1();
            if (activity.trace.size() + text.size() > 640) {
                activity.trace += "... ";
                break;
            }
            activity.trace += text + " ";
        }
        activity.trace += "= " + content.value("result").toObject().value("value").toString().toLatin1();
    }
    const auto text = QJsonDocument(content).toJson(QJsonDocument::Compact);
    // Retain the original metadata for a bounded error if both forms overflow.
    const auto metadata = result;
    result.insert("isError", !content.value("ok").toBool());
    result.insert("structuredContent", content);
    result.insert("content", QJsonArray{QJsonObject{{"type", "text"}, {"text", QString::fromUtf8(text)}}});
    const QJsonObject envelope{{"jsonrpc", "2.0"}, {"id", id}, {"result", result}};
    auto body = QJsonDocument(envelope).toJson(QJsonDocument::Compact);
    if (body.size() > responseBytes && content.value("ok").toBool())
        return toolResult(name, id, metadata, failure("OUTPUT_LIMIT", "Reduce result size."), arguments, false);
    return {200, body, activity};
}

Dispatch dispatch(const Request &request, const QJsonObject &rpc, bool legacy, bool trace, Frame *frame) {
    const auto id = rpc.value("id");
    auto key = [](QJsonValue value) {
        return QJsonDocument(QJsonArray{value}).toJson(QJsonDocument::Compact);
    };
    if (frame && !id.isUndefined()) frame->id = key(id);
    const auto method = rpc.value("method").toString();
    if (rpc.value("jsonrpc") != "2.0" || method.isEmpty() || rpc.contains("result") ||
        rpc.contains("error")) return error(-32600, "Invalid request", id);
    const auto params = rpc.value("params").toObject();
    const auto meta = params.value("_meta").toObject();
    const auto revision = meta.value(protocolKey).toString();
    const auto invalid = [&] { return error(-32602, "Invalid params", id); };
    const auto mismatch = [&] { return error(-32020, "Header mismatch", id); };
    const auto &headers = request.headers;
    const auto versionHeader = headers.value("mcp-protocol-version");
    const auto methodHeader = headers.value("mcp-method");
    constexpr auto older = "2025-06-18";
    if (legacy) {
        // An operator selects this revision for the whole instance. Never
        // interpret a malformed modern request as a legacy one.
        if (headers.contains("mcp-method") || headers.contains("mcp-name") ||
            meta.contains(protocolKey) || meta.contains(capabilitiesKey) ||
            (rpc.contains("params") && !rpc.value("params").isObject())) return invalid();
        if (method == "initialize") {
            const auto client = params.value("clientInfo").toObject();
            if (id.isUndefined() || params.value("protocolVersion") != older ||
                !params.value("capabilities").isObject() ||
                !client.value("name").isString() || !client.value("version").isString() ||
                (headers.contains("mcp-protocol-version") && versionHeader != older)) return invalid();
        } else if (!frame && versionHeader != older) return invalid();
    }
    // Acknowledge legacy initialization and extension notifications without
    // invoking any request handler or sending a JSON reply.
    if (id.isUndefined()) {
        if (frame && method == "notifications/cancelled") {
            const auto target = params.value("requestId");
            if (target.isString() || target.isDouble()) frame->cancel = key(target);
        }
        if (method.startsWith("notifications/") &&
            (!rpc.contains("params") || rpc.value("params").isObject())) return Response{202};
        return error(-32600, "Invalid request");
    }
    if (!legacy) {
        if (revision.isEmpty()) return invalid();
        if (!frame) {
            if (!plain(versionHeader) || versionHeader != revision.toUtf8() ||
                !plain(methodHeader) || methodHeader != method.toUtf8()) return mismatch();
            if (method == "tools/call" || method == "prompts/get" || method == "resources/read") {
                const auto name = params.value(method == "resources/read" ? "uri" : "name");
                if (!matchesName(headers.value("mcp-name"), name)) return mismatch();
            } else if (headers.contains("mcp-name")) return mismatch();
        }
        if (revision != version)
            return error(-32022, "Unsupported protocol version", id,
                         {{"requested", revision}, {"supported", QJsonArray{version}}});
        if (!meta.value(capabilitiesKey).isObject()) return invalid();
        if (meta.contains(clientKey)) {
            const auto info = meta.value(clientKey).toObject();
            if (!info.value("name").isString() || !info.value("version").isString()) return invalid();
        }
    }
    const QJsonObject info{{"name", "omarpn-mcp"}, {"version", OMARPN_VERSION}};
    QJsonObject result{{"resultType", "complete"},
                       {"_meta", QJsonObject{{"io.modelcontextprotocol/serverInfo", info}}}};
    if (legacy) result = {};
    if (legacy && method == "initialize") {
        result = {{"protocolVersion", older}, {"serverInfo", info},
                  {"capabilities", QJsonObject{{"tools", QJsonObject{}}}}};
    } else if (!legacy && method == "server/discover") {
        result.insert("supportedVersions", QJsonArray{version});
        result.insert("capabilities", QJsonObject{{"tools", QJsonObject{}}});
    } else if (method == "tools/list") {
        if (params.contains("cursor")) return invalid();
        result.insert("tools", tools());
    } else if (method == "tools/call") {
        const auto name = params.value("name").toString();
        bool known = false;
        for (const auto tool : tools())
            if (tool.toObject()["name"] == name) known = true;
        if (!known || name.isEmpty()) return error(-32602, "Unknown tool", id);
        if (params.contains("arguments") && !params.value("arguments").isObject()) return invalid();
        const auto arguments = params.value("arguments").toObject();
        return Work{[name, id, result, arguments, trace](const std::atomic_bool &cancelled, QDeadlineTimer deadline) {
            return toolResult(name, id, result, executeTool(name, arguments, cancelled, deadline), arguments, trace);
        }, toolResult(name, id, result, timeoutResult(), arguments, false)};
    } else {
        return error(-32601, "Method not found", id);
    }
    const QJsonObject envelope{{"jsonrpc", "2.0"}, {"id", id}, {"result", result}};
    return Response{200, QJsonDocument(envelope).toJson(QJsonDocument::Compact), {method.toLatin1()}};
}
}

Dispatch protocol(const Request &request, bool legacy, bool trace, Frame *frame) {
    try {
        return dispatch(request, parse(request.body), legacy, trace, frame);
    } catch (const simdjson::simdjson_error &) {
        return error(-32700, "Parse error");
    } catch (const InvalidRequest &) {
        return error(-32600, "Invalid request");
    }
}
}
