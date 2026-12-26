#include "llm.h"
#include "terminal.h"
#include <QHostAddress>
#include <QJsonDocument>
#include <QCoreApplication>
#include <QEvent>

namespace Terminal::Llm {
QUrl endpoint(const QString &text) {
    static const QRegularExpression safe(R"(\Ahttps?://[a-zA-Z0-9.\[\]:_-]+(?:/[a-zA-Z0-9._~/-]*)?\z)");
    if (text.size() > 512 || !safe.match(text).hasMatch()) return {};
    QUrl url(text, QUrl::StrictMode);
    if (!url.isValid() || url.host().isEmpty() || url.port() == 0 ||
        text.section('/', 2, 2).endsWith(':') || url.path().split('/').contains("..")) return {};
    if (url.scheme() == "http") {
        if (url.host() == "localhost") url.setHost("127.0.0.1");
        else {
            const auto authority = text.section('/', 2, 2);
            const auto literal = authority.startsWith('[') ? authority.section(']', 0, 0).mid(1)
                                                          : authority.section(':', 0, 0);
            if (literal != url.host() || !QHostAddress(literal).isLoopback()) return {};
        }
    }
    url.setPort(url.port(url.scheme() == "https" ? 443 : 80));
    return url.adjusted(QUrl::NormalizePathSegments | QUrl::StripTrailingSlash);
}

bool validSetting(const QString &key, const QString &text) {
    if (key == "llm_url") return endpoint(text).isValid();
    if (text.size() > 128) return false;
    if (key.endsWith("_model"))
        return QRegularExpression(R"(\A[A-Za-z0-9][A-Za-z0-9._:/@+-]*\z)").match(text).hasMatch();
    if (key == "llm_api_key_env")
        return QRegularExpression(R"(\A[A-Za-z_][A-Za-z0-9_]*\z)").match(text).hasMatch();
    if (key.endsWith("_keep_alive"))
        return QRegularExpression(R"(\A(?:auto|0|[1-9][0-9]{0,5}[sm])\z)").match(text).hasMatch();
    if (key == "llm_temperature")
        return text == "auto" || (QRegularExpression(R"(\A[0-2](?:\.[0-9]{1,6})?\z)").match(text).hasMatch()
                                  && text.toDouble() <= 2);
    if (key == "llm_context_size") return text == "auto" || (text.toInt() > 0 && text.toInt() <= 10000000);
    return false;
}

void Client::configure(const Config &config) {
    ++generation;
    approved = false;
    evidence.clear();
    settings.clear();
    for (auto it = Config::registry().cbegin(); it != Config::registry().cend(); ++it)
        if (it.key().startsWith("llm_")) settings.insert(it.key(), config.value(it.key()));
    base = config.enabled ? endpoint(settings.value("llm_url")) : QUrl{};
    cancel();
}

QString Client::status() const {
    QStringList lines{"llm = " + QString(enabled() ? "on" : "off"),
                      "llm_consent = " + QString(approved ? "yes" : "no")};
    for (auto it = settings.cbegin(); it != settings.cend(); ++it) {
        const auto value = it.key() == "llm_url" ? base.toString(QUrl::FullyEncoded) : it.value();
        lines << it.key() + " = " + (value.isEmpty() ? "—" : value);
    }
    for (auto role : {Role::Solver, Role::Decision, Role::Embedding}) {
        const auto key = prefix(role);
        const auto item = evidence.value(role);
        const bool inactive = !enabled() || settings.value(key + "model").isEmpty();
        if (role != Role::Embedding)
            lines << key + "thinking_sent = " + (inactive ? "inactive" : item.sent.isEmpty() ? "—" : item.sent)
                  << key + "thinking_effective = " + (inactive ? "inactive" : "unknown");
        if (inactive || settings.value("llm_provider") != "ollama") lines << key + "keep_alive_active = no";
        if (item.inputTokens >= 0) lines << key + "input_tokens = " + QString::number(item.inputTokens);
        if (item.outputTokens >= 0) lines << key + "output_tokens = " + QString::number(item.outputTokens);
    }
    return lines.join('\n');
}

QString Client::binding() const {
    QStringList binding{base.toString(QUrl::FullyEncoded)};
    for (const auto &key : {"llm_provider", "llm_model", "llm_decision_model", "llm_embedding_model", "llm_api_key_env"})
        if (!settings.value(key).isEmpty()) binding << key + QString("=") + settings.value(key);
    return binding.join("  ");
}

bool Client::authorize(const Confirm &confirm) {
    if (!enabled()) return false;
    if (approved) return true;
    const auto requested = generation;
    approved = confirm && confirm(QObject::tr("Allow sending your questions to %1? [y/N]").arg(binding())) &&
               requested == generation;
    return approved;
}

QString Client::capabilities() const {
    QStringList lines{base.toString(QUrl::FullyEncoded)};
    for (auto role : {Role::Solver, Role::Decision, Role::Embedding}) {
        const auto name = settings.value(prefix(role) + "model");
        if (name.isEmpty()) continue;
        const auto info = evidence.value(role);
        lines << prefix(role) + "model = " + name
              << "revision = " + (info.revision.isEmpty() ? "unknown" : info.revision)
              << QString("json = ") + (info.json ? "verified" : "unknown")
              << QString("schema = ") + (info.schemaExample ? "example verified, enforcement unknown" : "unknown")
              << QString("embeddings = ") + (info.embedding ? "verified" : "unknown")
              << QString("tools = ") + (info.tools ? "advertised" : "unknown")
              << QString("context_max = ") + (info.context > 0 ? "advertised " + QString::number(info.context) : "unknown")
              << "context_allocated = unknown";
        QString thinking = info.advertisedThinking ? "advertised" : "unknown";
        if (info.levels == QJsonArray{false}) thinking = "unsupported";
        else if (!info.levels.isEmpty())
            thinking = "advertised " + QString::fromUtf8(QJsonDocument(info.levels).toJson(QJsonDocument::Compact));
        lines << "thinking = " + thinking;
    }
    if (lines.size() == 1) return "llm = off";
    return lines.join('\n');
}

static QString failure(Error error) {
    switch (error) {
    case Error::Authentication: case Error::Credential: return "llm_api_key_env";
    case Error::Budget: return "llm_context_size / llm_max_tokens";
    case Error::Cancelled: case Error::Consent: return QObject::tr("Cancelled");
    case Error::Timeout: return "llm_timeout";
    case Error::Unsupported: return QObject::tr("Unsupported reasoning mode. Try auto.");
    case Error::Redirect: return "HTTP 3xx";
    case Error::TooLarge: return "HTTP > 128 KiB";
    case Error::Truncated: return QObject::tr("Incomplete model response");
    case Error::Invalid: return QObject::tr("Invalid model response");
    default: return QObject::tr("Provider request failed");
    }
}

QString Client::diagnostics(const QString &action, const Confirm &confirm, const Wait &wait) {
    if (action == "status") return status();
    if (action == "capabilities") return capabilities();
    if (!enabled()) return "llm = off";
    if (!wait || !confirm || busy()) return failure(Error::Busy);
    const bool probe = action == "capabilities test";
    QList<Request> plan;
    if (action == "models" || probe) {
        Request list;
        list.operation = Operation::Models;
        plan << list;
    }
    if (action == "test" || probe) {
        for (auto role : {Role::Solver, Role::Decision, Role::Embedding}) {
            if ((!probe && role != Role::Solver) || settings.value(prefix(role) + "model").isEmpty()) continue;
            Request sample;
            sample.role = role;
            if (probe && settings.value("llm_provider") == "ollama") {
                sample.operation = Operation::Show;
                plan << sample;
            }
            sample.operation = role == Role::Embedding ? Operation::Embed : Operation::Chat;
            sample.input = "2 + 2";
            sample.instructions = "Return JSON with one integer field named answer.";
            if (probe && sample.operation == Operation::Chat)
                sample.schema = QJsonDocument::fromJson(R"({"type":"object","properties":{"answer":{"type":"integer"}},"required":["answer"],"additionalProperties":false})").object();
            plan << sample;
        }
    }
    if (plan.isEmpty()) return failure(Error::Invalid);
    const auto cost = QObject::tr("Up to %1 requests. Charges may apply.").arg(plan.size());
    // Approval is valid only for this fixed plan and never grants question consent.
    const auto requested = generation;
    const auto purpose = action == "models" ? QObject::tr("List models at %1? [y/N]")
        : probe ? QObject::tr("List models and test public examples at %1? [y/N]")
                : QObject::tr("Test a public example at %1? [y/N]");
    if (!confirm(cost + " " + purpose.arg(binding())) || generation != requested)
        return failure(Error::Consent);
    const QDeadlineTimer deadline(settings.value("llm_timeout").toInt() * 1000);
    for (auto &request : plan) {
        request.deadline = deadline;
        Response response;
        if (generation != requested) return failure(Error::Consent);
        const auto error = send(request, {}, [&](Response r) { response = std::move(r); }, true);
        if (error != Error::None) return prefix(request.role) + "model: " + failure(error);
        wait(*this);
        if (busy()) cancel();
        QCoreApplication::sendPostedEvents(nullptr, QEvent::DeferredDelete);
        if (response.error != Error::None) return prefix(request.role) + "model: " + failure(response.error);
        if (action == "models") return "models = " + QString::number(response.models.size()) + "\n" + response.models.join('\n');
        if (request.operation == Operation::Chat) {
            const auto actual = QJsonDocument::fromJson(response.content.toUtf8()).object();
            if (actual.size() != 1 || actual.value("answer") != 4) return failure(Error::Invalid);
            evidence[request.role].schemaExample = !request.schema.isEmpty();
        }
    }
    return probe ? capabilities() : "2 + 2 = 4";
}
}
