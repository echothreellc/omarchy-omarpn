#include "llm.h"
#include <algorithm>
#include <utility>
#include <QHostAddress>
#include <QJsonDocument>
#include <QNetworkAccessManager>
#include <QNetworkProxy>
#include <QNetworkReply>
#include <QTimer>

namespace Terminal::Llm {
namespace {
constexpr int maxBytes = 128 * 1024;
QString prefix(Role role) {
    if (role == Role::Decision) return "llm_decision_";
    if (role == Role::Embedding) return "llm_embedding_";
    return "llm_";
}

Response decode(const QByteArray &bytes, Operation op, bool native) {
    Response response;
    response.error = Error::Invalid;
    const auto object = QJsonDocument::fromJson(bytes).object();
    if (object.isEmpty() || object.contains("error")) return response;
    if (op == Operation::Models) {
        const auto array = object.value(native ? "models" : "data");
        if (!array.isArray()) return response;
        for (const auto &entry : array.toArray()) {
            const auto name = entry.toObject().value(native ? "name" : "id").toString();
            if (!validSetting("llm_model", name)) return response;
            response.models << name;
        }
    } else if (op == Operation::Embed) {
        const auto vectors = object.value(native ? "embeddings" : "data").toArray();
        if (vectors.size() != 1) return response;
        response.embedding = native ? vectors.first().toArray() :
            vectors.first().toObject().value("embedding").toArray();
        if (response.embedding.isEmpty() || response.embedding.size() > 8192) return response;
        for (const auto &value : std::as_const(response.embedding))
            if (!value.isDouble()) return response;
    } else {
        const auto choices = object.value("choices").toArray();
        if (native ? !object.value("done").toBool() : choices.size() != 1) return response;
        const auto answer = native ? object : choices.first().toObject();
        const auto reason = answer.value(native ? "done_reason" : "finish_reason").toString();
        if (reason == "length") {
            response.error = Error::Truncated;
            return response;
        }
        const auto message = answer.value("message").toObject();
        if (reason != "stop" || message.value("role") != "assistant" ||
            message.contains("tool_calls") || message.contains("function_call") ||
            message.value("content").toString().isEmpty()) return response;
        response.content = message.value("content").toString();
    }
    const auto usage = native ? object : object.value("usage").toObject();
    response.inputTokens = usage.value(native ? "prompt_eval_count" : "prompt_tokens").toInteger(-1);
    response.outputTokens = usage.value(native ? "eval_count" : "completion_tokens").toInteger(-1);
    response.error = Error::None;
    return response;
}
}

Error Client::start(const Request &request, const Confirm &confirm, Completion done) {
    if (active) return Error::Busy;
    if (!enabled()) return Error::Disabled;
    const bool native = settings.value("llm_provider") == "ollama";
    const auto op = request.operation;
    const auto role = prefix(request.role);
    const auto model = settings.value(role + "model");
    if (model.isEmpty() || !done || (op == Operation::Embed) != (request.role == Role::Embedding))
        return Error::Invalid;
    const auto deadline = std::min(request.deadline, QDeadlineTimer(settings.value("llm_timeout").toInt() * 1000));
    QUrl url = base;
    QString path = url.path();
    if (path.endsWith('/')) path.chop(1);
    QJsonObject body;
    if (op == Operation::Models) {
        path += native ? "/api/tags" : "/models";
    } else {
        if (request.input.isEmpty() || request.input.toUtf8().size() > 8192) return Error::Budget;
        body.insert("model", model);
        if (op == Operation::Embed) {
            path += native ? "/api/embed" : "/embeddings";
            body.insert("input", request.input);
            if (native) body.insert("truncate", false);
        } else {
            path += native ? "/api/chat" : "/chat/completions";
            const int context = settings.value("llm_context_size").toInt();
            int limit = settings.value("llm_max_tokens").toInt();
            if (request.role == Role::Decision) limit = qMin(limit, 64);
            body.insert("stream", false);
            body.insert("messages", QJsonArray{
                QJsonObject{{"role", "system"}, {"content", request.instructions}},
                QJsonObject{{"role", "user"}, {"content", request.input}}});
            const auto temperature = settings.value("llm_temperature");
            if (native) {
                QJsonObject options{{"num_predict", limit}};
                if (context) options.insert("num_ctx", context);
                if (temperature != "auto") options.insert("temperature", temperature.toDouble());
                body.insert("options", options);
                body.insert("format", request.schema.isEmpty() ? QJsonValue("json") : QJsonValue(request.schema));
            } else {
                body.insert("max_completion_tokens", limit);
                if (temperature != "auto") body.insert("temperature", temperature.toDouble());
                QJsonObject format{{"type", "json_object"}};
                if (!request.schema.isEmpty()) {
                    format.insert("type", "json_schema");
                    format.insert("json_schema", QJsonObject{{"name", "calculation"}, {"strict", true},
                                                            {"schema", request.schema}});
                }
                body.insert("response_format", format);
            }
            // Conservative byte estimate, including the schema and message framing.
            if (context && QJsonDocument(body).toJson(QJsonDocument::Compact).size() + limit + 32 > context)
                return Error::Budget;
        }
    }
    const auto payload = QJsonDocument(body).toJson(QJsonDocument::Compact);
    if (payload.size() > maxBytes) return Error::Budget;
    if (deadline.hasExpired()) return Error::Timeout;
    if (!authorize(confirm)) return Error::Consent;
    if (deadline.hasExpired()) return Error::Timeout;
    if (active) return Error::Busy;
    url.setPath(path);
    QNetworkRequest http(url);
    http.setAttribute(QNetworkRequest::RedirectPolicyAttribute, QNetworkRequest::ManualRedirectPolicy);
    http.setAttribute(QNetworkRequest::CookieLoadControlAttribute, QNetworkRequest::Manual);
    http.setAttribute(QNetworkRequest::CookieSaveControlAttribute, QNetworkRequest::Manual);
    http.setRawHeader("Accept-Encoding", "identity");
    const auto variable = settings.value("llm_api_key_env");
    if (!variable.isEmpty()) {
        const auto key = qgetenv(variable.toLatin1().constData());
        if (key.isEmpty() || key.size() > 8192 ||
            std::any_of(key.begin(), key.end(), [](char c) { return c < 33 || c > 126; }))
            return Error::Credential;
        http.setRawHeader("Authorization", "Bearer " + key);
    }
    // One manager per transaction prevents authentication, proxy or cookie
    // state from following a configuration change.
    auto *network = new QNetworkAccessManager(this);
    if (QHostAddress(url.host()).isLoopback() || url.host() == "localhost")
        network->setProxy(QNetworkProxy::NoProxy);
    if (op == Operation::Models) active = network->get(http);
    else {
        http.setHeader(QNetworkRequest::ContentTypeHeader, "application/json");
        active = network->post(http, payload);
    }
    completion = std::move(done);
    auto *reply = active;
    reply->setReadBufferSize(maxBytes + 1);
    QTimer::singleShot(deadline.remainingTime(), Qt::PreciseTimer, reply, [this, reply] {
        if (active == reply) cancel(Error::Timeout);
    });
    connect(reply, &QNetworkReply::readyRead, this, [this, reply] {
        if (active != reply) return;
        buffer += reply->read(maxBytes + 1 - buffer.size());
        if (buffer.size() > maxBytes) cancel(Error::TooLarge);
    });
    connect(reply, &QNetworkReply::finished, this, [this, reply, op, native, deadline] {
        if (active != reply) return;
        const auto status = reply->attribute(QNetworkRequest::HttpStatusCodeAttribute).toInt();
        Response result;
        if (deadline.hasExpired()) result.error = Error::Timeout;
        else if (status >= 300 && status < 400) result.error = Error::Redirect;
        else if (status == 401 || status == 403) result.error = Error::Authentication;
        else if (reply->error() != QNetworkReply::NoError || status != 200) result.error = Error::Network;
        else if (reply->hasRawHeader("Content-Encoding") && reply->rawHeader("Content-Encoding") != "identity")
            result.error = Error::Invalid;
        else {
            buffer += reply->read(maxBytes + 1 - buffer.size());
            if (buffer.size() > maxBytes) result.error = Error::TooLarge;
            else result = decode(buffer, op, native);
        }
        finish(std::move(result));
    });
    return Error::None;
}

void Client::finish(Response result) {
    auto *reply = std::exchange(active, nullptr);
    auto callback = std::exchange(completion, {});
    buffer.clear();
    reply->disconnect(this);
    if (reply->isRunning()) reply->abort();
    reply->manager()->deleteLater();
    callback(std::move(result));
}

void Client::cancel(Error reason) {
    if (!active) return;
    Response result;
    result.error = reason;
    finish(std::move(result));
}
}
