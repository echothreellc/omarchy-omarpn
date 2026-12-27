#include <QSet>
#include <cmath>
#include "llm.h"
#include "unitdecision.h"
#include <algorithm>
#include <utility>
#include <QHostAddress>
#include <QJsonDocument>
#include <QNetworkAccessManager>
#include <QNetworkProxy>
#include <QNetworkReply>
#include <QSslConfiguration>
#include <QSslError>
#include <QCryptographicHash>
#include <QTimer>

namespace Terminal::Llm {
// Qt overwrites duplicate members. Scan strings and scopes first, letting Qt
// decode individual names and then validate the full JSON grammar.
static QJsonObject parseObject(const QByteArray &bytes, int limit) {
    if (bytes.size() > limit || !bytes.isValidUtf8()) return {};
    QList<QSet<QString>> scopes;
    for (qsizetype i = 0; i < bytes.size(); ++i) {
        const auto c = bytes[i];
        if (c == '[' || c == '{') {
            if (scopes.size() >= 16) return {};
            scopes.append(QSet<QString>{});
        } else if (c == ']' || c == '}') {
            if (scopes.isEmpty()) return {};
            scopes.removeLast();
        } else if (c == '"') {
            const auto start = i;
            while (++i < bytes.size() && bytes[i] != '"') {
                if (static_cast<unsigned char>(bytes[i]) < 32) return {};
                if (bytes[i] == '\\') {
                    if (++i >= bytes.size() || !QByteArrayLiteral("\"\\/bfnrtu").contains(bytes[i])) return {};
                }
            }
            if (i == bytes.size()) return {};
            auto next = i + 1;
            while (next < bytes.size() && QByteArrayLiteral(" \r\n\t").contains(bytes[next])) ++next;
            if (next == bytes.size() || bytes[next] != ':') continue;
            const auto name = QJsonDocument::fromJson("[" + bytes.mid(start, i - start + 1) + "]").array();
            if (scopes.isEmpty() || name.size() != 1) return {};
            auto &keys = scopes.last();
            const auto key = name.first().toString();
            if (keys.contains(key)) return {};
            keys.insert(key);
        }
    }
    return QJsonDocument::fromJson(bytes).object();
}

QJsonObject strictObject(const QByteArray &bytes) { return parseObject(bytes, 128 * 1024); }

QString Client::prefix(Role role) {
    if (role == Role::Decision) return "llm_decision_";
    if (role == Role::Embedding) return "llm_embedding_";
    return "llm_";
}

constexpr int maxBytes = 128 * 1024;

bool systemOneModel(const QString &model) {
    return QStringList{"tev1","nimble","clef","clef-flash"}.contains(model.section('/',-1).section(':',0,0));
}

const QStringList &decisionTopics() {
    static const QStringList topics{"speed","time","distance","area","volume","temperature",
                                    "conversion","arithmetic","percent","geometry","other"};
    return topics;
}

namespace {
Response decode(const QByteArray &bytes, Operation op, bool native, int count, int limit,
                const QStringList &finalists) {
    Response response;
    response.error = Error::Invalid;
    const auto object = parseObject(bytes, limit);
    if (object.isEmpty() || object.contains("error")) return response;
    // Truncated or invalid replies can still report billable tokens.
    const auto usage = native ? object : object.value("usage").toObject();
    response.inputTokens = usage.value(native ? "prompt_eval_count" : "prompt_tokens").toInteger(-1);
    response.outputTokens = usage.value(native ? "eval_count" : "completion_tokens").toInteger(-1);
    if (op == Operation::SystemOne) {
        const auto counts = object.value("usage").toObject();
        response.inputTokens = counts.value("input_tokens").toInteger(-1);
        response.outputTokens = counts.value("output_tokens").toInteger(-1);
    }
    response.totalTokens = usage.value("total_tokens").toInteger(-1);
    if (response.totalTokens < 0 && response.inputTokens >= 0 && response.outputTokens >= 0 &&
        response.outputTokens <= std::numeric_limits<qint64>::max() - response.inputTokens)
        response.totalTokens = response.inputTokens + response.outputTokens;
    if (op == Operation::Models) {
        const auto array = object.value(native ? "models" : "data");
        if (!array.isArray()) return response;
        for (const auto &entry : array.toArray()) {
            const auto name = entry.toObject().value(native ? "name" : "id").toString();
            if (!validSetting("llm_model", name)) return response;
            response.models << name;
            const auto quant = entry.toObject().value("details").toObject().value("quantization_level").toString();
            if (native && QRegularExpression(R"(\A[A-Z0-9_]{1,24}\z)").match(quant).hasMatch())
                response.quantization.insert(name, quant);
            const auto digest = entry.toObject().value("digest").toString();
            if (QRegularExpression(R"(\A(?:sha256:)?[0-9a-f]{64}\z)").match(digest).hasMatch())
                response.revisions.insert(name, digest);
            else if (const auto revision = entry.toObject().value("revision").toString();
                     QRegularExpression(R"(\A[A-Za-z0-9._:+-]{1,128}\z)").match(revision).hasMatch())
                response.revisions.insert(name, revision);
            else if (!native && entry.toObject().value("created").isDouble())
                response.revisions.insert(name, QString::number(entry.toObject().value("created").toInteger()));
        }
    } else if (op == Operation::Show) {
        auto &metadata = response.metadata;
        const auto caps = object.value("capabilities").toArray();
        metadata.tools = caps.contains("tools");
        metadata.advertisedThinking = caps.contains("thinking");
        const auto levels = object.value("thinking").toObject().value("values").toArray();
        for (const auto &level : levels) {
            if (!level.isBool() && level != "low" && level != "medium" && level != "high") return response;
            metadata.levels.append(level);
        }
        const auto info = object.value("model_info").toObject();
        const auto arch = info.value("general.architecture").toString();
        if (!arch.isEmpty()) metadata.context = info.value(arch + ".context_length").toInt();
        if (caps.isEmpty() && levels.isEmpty() && info.isEmpty()) return response;
    } else if (op == Operation::Embed) {
        const auto vectors = object.value(native ? "embeddings" : "data").toArray();
        if (vectors.size() != count) return response;
        QSet<int> seen;
        for (int i = 0; i < count; ++i) {
            const auto item = vectors.at(i).toObject();
            const int position = native ? i : item.value("index").toInt(count == 1 && !item.contains("index") ? 0 : -1);
            if (position < 0 || position >= count || seen.contains(position)) return response;
            seen.insert(position);
            const auto row = native ? vectors.at(i).toArray() : item.value("embedding").toArray();
            if (row.isEmpty() || row.size() > 8192) return response;
            if (!i) {
                response.dimension = row.size();
                response.vectors.resize(count * row.size());
                if (count == 1) response.embedding = row;
            }
            if (row.size() != response.dimension) return response;
            double norm = 0;
            for (const auto &value : row) {
                if (!value.isDouble() || !std::isfinite(value.toDouble())) return response;
                norm = std::hypot(norm, value.toDouble());
            }
            if (!norm || !std::isfinite(norm)) return response;
            for (int j = 0; j < row.size(); ++j)
                response.vectors[position * row.size() + j] = float(row.at(j).toDouble() / norm);
        }
    } else if (op == Operation::SystemOne) {
        response.unitScores = UnitDecision::decode(object.value("answers").toObject(), finalists);
        if (response.unitScores.isEmpty()) return response;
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
    if (native) {
        auto milliseconds = [&](const QString &key) {
            const auto ns = object.value(key).toInteger(-1);
            return ns < 0 ? -1 : ns / 1000000;
        };
        response.loadMs = milliseconds("load_duration");
        response.generationMs = milliseconds("eval_duration");
    }
    response.error = Error::None;
    return response;
}
}

Error Client::start(const Request &request, const Confirm &confirm, Completion done) {
    return send(request, confirm, std::move(done), false);
}

Error Client::send(const Request &request, const Confirm &confirm, Completion done, bool diagnostic) {
    if (active) return Error::Busy;
    const bool embedding = request.operation == Operation::Embed;
    const bool listing = request.operation == Operation::Models;
    const bool configured = listing ? base.isValid() : embedding ? canEmbed() : enabled();
    if (!configured) return Error::Disabled;
    if (request.batch.size() > 8 || (!embedding && !request.batch.isEmpty())) return Error::Invalid;
    const int count = qMax(1, int(request.batch.size()));
    const int limitBytes = embedding ? count * 8192 * 32 + 4096 : maxBytes;
    const bool native = settings.value("llm_provider") == "ollama";
    const auto op = request.operation;
    const auto role = prefix(request.role);
    const auto model = settings.value(role + "model");
    if (op == Operation::SystemOne && (request.role != Role::Decision ||
        settings.value("llm_decision_thinking") == "on")) return Error::Unsupported;
    if ((!listing && model.isEmpty()) || !done || (op == Operation::Show && !native) ||
        (op == Operation::Embed && request.role != Role::Embedding) ||
        (op == Operation::Chat && request.role == Role::Embedding))
        return Error::Invalid;
    const auto deadline = std::min(request.deadline, QDeadlineTimer(settings.value("llm_timeout").toInt() * 1000));
    QUrl url = base;
    QString path = url.path();
    if (path.endsWith('/')) path.chop(1);
    QJsonObject body;
    QString sent;
    if (op == Operation::Show) {
        path += "/api/show";
        body.insert("model", model);
    } else if (op == Operation::Models) {
        path += native ? "/api/tags" : "/models";
    } else {
        if (request.batch.isEmpty() && (request.input.isEmpty() || request.input.toUtf8().size() > 8192)) return Error::Budget;
        body.insert("model", model);
        const auto keep = settings.value(role + "keep_alive");
        if (native && keep != "auto") body.insert("keep_alive", keep == "0" ? QJsonValue(0) : QJsonValue(keep));
        if (op == Operation::SystemOne) {
            path += native ? "/v1/systemone" : "/systemone";
            body.remove("keep_alive");
            body.insert("state",request.input);
            const auto questions = UnitDecision::questions(request.unitFinalists, request.countryHint);
            if (questions.isEmpty()) return Error::Invalid;
            body.insert("questions", questions);
        } else if (op == Operation::Embed) {
            path += native ? "/api/embed" : "/embeddings";
            for (const auto &text : request.batch)
                if (text.isEmpty() || text.toUtf8().size() > 8256) return Error::Budget;
            body.insert("input", request.batch.isEmpty() ? QJsonValue(request.input) : QJsonArray::fromStringList(request.batch));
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
            const auto thinking = settings.value(role + "thinking");
            sent = "omitted";
            if (thinking != "auto") {
                const bool on = thinking == "on";
                if (native) {
                    const auto levels = evidence.value(request.role).levels;
                    QJsonValue value(on);
                    if (!levels.isEmpty() && !levels.contains(value)) {
                        if (!on || !levels.contains("medium")) return Error::Unsupported;
                        value = "medium";
                    } else if (levels.isEmpty() && model.startsWith("gpt-oss")) {
                        if (!on) return Error::Unsupported;
                        value = "medium";
                    }
                    body.insert("think", value);
                    sent = "think=" + value.toVariant().toString();
                } else {
                    const QString effort = on ? "medium" : "none";
                    body.insert("reasoning_effort", effort);
                    sent = "reasoning_effort=" + effort;
                }
            }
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
    if (!diagnostic) {
        if (op == Operation::Models || op == Operation::Show) {
            const auto requested = generation;
            if (!confirm || !confirm(QObject::tr("List models at %1?").arg(binding())) ||
                requested != generation) return Error::Consent;
        } else if (!authorize(confirm, embedding)) return Error::Consent;
    }
    if (deadline.hasExpired()) return Error::Timeout;
    if (active) return Error::Busy;
    url.setPath(path);
    // Connect locally even if the resolver maps localhost elsewhere. Preserve
    // the original HTTPS identity for certificate validation and virtual hosts.
    const bool localTls = url.scheme() == "https" && url.host() == "localhost";
    const auto authority = url.authority();
    if (localTls) url.setHost("127.0.0.1");
    QNetworkRequest http(url);
    if (localTls) {
        http.setPeerVerifyName("localhost");
        http.setRawHeader("Host", authority.toLatin1());
    }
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
    if (url.scheme() == "http" || QHostAddress(url.host()).isLoopback() || url.host() == "localhost")
        network->setProxy(QNetworkProxy::NoProxy);
    if (op == Operation::Models) active = network->get(http);
    else {
        http.setHeader(QNetworkRequest::ContentTypeHeader, "application/json");
        active = network->post(http, payload);
    }
    // Only dispatched requests reach this point. finish() also handles cancellation and timeout.
    completion = [this, op, name = listing ? QString() : model, done = std::move(done)](Response result) {
        auto &row = usage[name];
        ++row.requests;
        if (op != Operation::Models && op != Operation::Show) {
            row.input.add(result.inputTokens);
            row.output.add(result.outputTokens);
        }
        done(std::move(result));
    };
    if (op == Operation::Chat) evidence[request.role].sent = sent;
    auto *reply = active;
    reply->setReadBufferSize(limitBytes + 1);
    connect(reply, &QNetworkReply::sslErrors, this, [this, reply, deadline](const QList<QSslError> &errors) {
        // An issuer exception never overrides name, validity, revocation or
        // signature errors. Apply only the exact errors on this handshake.
        if (active != reply || errors.isEmpty() || !confirmProvider) return;
        for (const auto &error : errors) {
            switch (error.error()) {
            case QSslError::SelfSignedCertificate:
            case QSslError::SelfSignedCertificateInChain:
            case QSslError::UnableToGetIssuerCertificate:
            case QSslError::UnableToGetLocalIssuerCertificate:
            case QSslError::UnableToVerifyFirstCertificate:
            case QSslError::CertificateUntrusted:
                break;
            default: return;
            }
        }
        const auto peer = reply->sslConfiguration().peerCertificate();
        if (peer.isNull() || deadline.hasExpired()) return;
        const auto fingerprint = QString::fromLatin1(peer.digest(QCryptographicHash::Sha256).toHex(':').toUpper());
        if (trustCertificate(fingerprint) && active == reply && !deadline.hasExpired())
            reply->ignoreSslErrors(errors);
    });
    QTimer::singleShot(deadline.remainingTime(), Qt::PreciseTimer, reply, [this, reply] {
        if (active == reply) cancel(Error::Timeout);
    });
    connect(reply, &QNetworkReply::readyRead, this, [this, reply, limitBytes] {
        if (active != reply) return;
        buffer += reply->read(limitBytes + 1 - buffer.size());
        if (buffer.size() > limitBytes) cancel(Error::TooLarge);
    });
    connect(reply, &QNetworkReply::finished, this, [this, reply, op, native, deadline, count, limitBytes, role = request.role,
                                                        finalists = request.unitFinalists] {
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
            buffer += reply->read(limitBytes + 1 - buffer.size());
            if (buffer.size() > limitBytes) result.error = Error::TooLarge;
            else result = decode(buffer, op, native, count, limitBytes, finalists);
        }
        if (result.error == Error::None) {
            if (op == Operation::Models) {
                for (auto r : {Role::Solver, Role::Decision, Role::Embedding}) {
                    const auto name = settings.value(prefix(r) + "model");
                    auto revision = result.revisions.value(name);
                    if (native && !name.contains(':')) revision = result.revisions.value(name + ":latest", revision);
                    auto &item = evidence[r];
                    if (r == Role::Embedding && revision != item.revision) {
                        index = functionIndex = {};
                        databaseBytes = -1;
                    }
                    if (revision.isEmpty() || revision != item.revision) item = {};
                    item.revision = revision;
                }
            } else {
                auto &item = evidence[role];
                if (op == Operation::Show) {
                    result.metadata.revision = item.revision;
                    item = result.metadata;
                } else {
                    item.inputTokens = result.inputTokens;
                    item.outputTokens = result.outputTokens;
                    if (op == Operation::Chat)
                        item.json = !strictObject(result.content.toUtf8()).isEmpty();
                    else if (op == Operation::Embed) item.embedding = true;
                }
            }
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
