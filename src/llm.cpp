#include "askstyle.h"
#include "llm.h"
#include "terminal.h"
#include <QHostAddress>
#include <QCryptographicHash>
#include <QJsonDocument>
#include <QCoreApplication>
#include <QEvent>
#include <QElapsedTimer>
#include <QScopedValueRollback>
#include <utility>

namespace Terminal::Llm {
static bool loopback(const QUrl &url) {
    // Both transports pin the exact localhost name to loopback.
    return url.host() == "localhost" || QHostAddress(url.host()).isLoopback();
}

bool networkHttp(const QUrl &url) {
    return url.scheme() == "http" && !loopback(url);
}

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
            // Reject ambiguous IPv4 abbreviations such as 127.1. A host
            // name is remote even if its DNS result happens to be local.
            if (!QHostAddress(url.host()).isNull() && literal != url.host()) return {};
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
    clearInspection();
    ++generation;
    index = functionIndex = {};
    databaseBytes = -1;
    evidence.clear();
    settings.clear();
    for (auto it = Config::registry().cbegin(); it != Config::registry().cend(); ++it)
        if (it.key().startsWith("llm_")) settings.insert(it.key(), config.value(it.key()));
    base = config.enabled ? endpoint(settings.value("llm_url")) : QUrl{};
    resetApprovals();
    providerConfigured = config.enabled && (config.saved.contains("llm_provider") || base.isValid());
    cancel();
}

QString Client::status() const {
    QStringList lines{"llm = " + QString(enabled() ? "on" : "off"),
                      "llm_consent = " + QString((enabled() || canEmbed()) && loopback(base) ? "auto" : approved ? "yes" : "no")};
    lines << "llm_diagnostic_consent = " + QString(base.isValid() && loopback(base) ? "auto" :
                                                 diagnosticsApproved ? "yes" : "no");
    lines << "llm_certificate_consent = " + QString(!trustedFingerprint.isEmpty() ? "yes" :
        !settings.value("llm_trust_certificate").isEmpty() ? "saved" : "no");
    if (networkHttp(base))
        lines << QObject::tr("Unencrypted HTTP. Questions and any API key travel in clear text.");
    for (auto it = settings.cbegin(); it != settings.cend(); ++it) {
        const auto value = it.key() == "llm_url" ? base.toString(QUrl::FullyEncoded) : it.value();
        lines << it.key() + " = " + (value.isEmpty() ? "—" : value);
    }
    for (auto role : {Role::Solver, Role::Decision, Role::Embedding}) {
        const auto key = prefix(role);
        const auto item = evidence.value(role);
        const bool inactive = role == Role::Embedding ? !canEmbed() : !enabled() || settings.value(key + "model").isEmpty();
        if (role != Role::Embedding)
            lines << key + "thinking_sent = " + (inactive ? "inactive" : item.sent.isEmpty() ? "—" : item.sent)
                  << key + "thinking_effective = " + (inactive ? "inactive" : "unknown");
        if (inactive || settings.value("llm_provider") != "ollama") lines << key + "keep_alive_active = no";
        if (item.inputTokens >= 0) lines << key + "input_tokens = " + QString::number(item.inputTokens);
        if (item.outputTokens >= 0) lines << key + "output_tokens = " + QString::number(item.outputTokens);
    }
    return lines.join('\n');
}

QuestionDestination Client::questionDestination() const {
    return {base, settings.value("llm_provider"), settings.value("llm_model"),
            settings.value("llm_decision_model"), settings.value("llm_embedding_model"),
            settings.value("llm_api_key_env")};
}

QString Client::binding() const {
    QStringList binding{base.toString(QUrl::FullyEncoded)};
    for (const auto &key : {"llm_provider", "llm_model", "llm_decision_model", "llm_embedding_model", "llm_api_key_env"})
        if (!settings.value(key).isEmpty()) binding << key + QString("=") + settings.value(key);
    return binding.join("  ");
}

QString Client::approvalId(const QString &key, const QString &fingerprint) const {
    // Bind each grant to its purpose and every effective model setting.
    QJsonObject scope{{"purpose", key}, {"certificate", fingerprint}};
    for (auto it = settings.cbegin(); it != settings.cend(); ++it)
        if (!it.key().startsWith("llm_trust_")) scope.insert(it.key(), it.value());
    const auto bytes = QJsonDocument(scope).toJson(QJsonDocument::Compact);
    return QString::fromLatin1(QCryptographicHash::hash(bytes, QCryptographicHash::Sha256).toHex());
}

void Client::resetApprovals() {
    approved = settings.value("llm_trust_questions") == approvalId("llm_trust_questions");
    diagnosticsApproved = settings.value("llm_trust_diagnostics") == approvalId("llm_trust_diagnostics");
    trustedFingerprint.clear();
}

bool Client::askApproval(const QString &key, const QuestionDestination &target) {
    if (!confirmProvider) return false;
    const auto requested = generation;
    const auto choice = confirmProvider(target);
    if (requested != generation || choice == Approval::Decline) return false;
    if (choice == Approval::Always) {
        const auto id = approvalId(key, target.fingerprint);
        if (!saveApproval || !saveApproval(key, id)) return false;
        settings[key] = id;
    }
    return true;
}

bool Client::trustCertificate(const QString &fingerprint) {
    if (fingerprint.isEmpty()) return false;
    if (trustedFingerprint == fingerprint) return true;
    auto target = questionDestination();
    target.fingerprint = fingerprint;
    const QString key = "llm_trust_certificate";
    if (settings.value(key) != approvalId(key, fingerprint) && !askApproval(key, target)) return false;
    trustedFingerprint = fingerprint;
    return true;
}

bool Client::authorize(const Confirm &confirm, bool embedding) {
    if (!(embedding ? canEmbed() : enabled())) return false;
    if (loopback(base) || approved) return true;
    if (confirmProvider) {
        approved = askApproval("llm_trust_questions", questionDestination());
        return approved;
    }
    const auto requested = generation;
    QStringList prompt{QObject::tr("Permission covers /ask and /llm retrieval test."),
                       QObject::tr("Access lasts until settings change or the session ends."), ""};
    if (networkHttp(base))
        prompt << QObject::tr("Unencrypted HTTP. Questions and any API key travel in clear text.");
    prompt << QObject::tr("Charges may apply.") << ""
           << QObject::tr("Allow sending your questions to %1?").arg(binding());
    approved = confirm && confirm(prompt.join('\n')) && requested == generation;
    return approved;
}

bool Client::needsDiagnosticConsent() const {
    return !loopback(base) && !diagnosticsApproved;
}

bool Client::authorizeDiagnostics(const QString &action, int requests, const QString &sample, bool fullBuild) {
    if (!base.isValid()) return false;
    if (!needsDiagnosticConsent()) return true;
    auto target = questionDestination();
    target.diagnosticCommand = "/llm " + action;
    target.requests = requests;
    target.probeText = sample;
    target.fullBuild = fullBuild;
    if (!askApproval("llm_trust_diagnostics", target)) return false;
    diagnosticsApproved = true;
    return true;
}

QString Client::capabilities() const {
    QStringList lines{QObject::tr("Server URL") + "  " + base.toString(QUrl::FullyEncoded)};
    const auto unknown = QObject::tr("Unknown");
    const auto verified = QObject::tr("Verified");
    const auto advertised = QObject::tr("Advertised");
    auto row = [&](const QString &label, const QString &value, const QString &mark = {}) {
        const auto symbol = value == unknown ? QString("○") : mark;
        lines << "  " + symbol.leftJustified(1) + " " + label.leftJustified(20) + "  " + value;
    };
    for (auto role : {Role::Solver, Role::Decision, Role::Embedding}) {
        const auto name = settings.value(prefix(role) + "model");
        if (name.isEmpty()) continue;
        const auto info = evidence.value(role);
        const auto title = role == Role::Solver ? QObject::tr("Solver model") :
                           role == Role::Decision ? QObject::tr("Decision model") : QObject::tr("Embedding model");
        lines << "" << title + "  ·  " + name;
        if (role == Role::Embedding) {
            row(QObject::tr("Embeddings"), info.embedding ? verified : unknown, "✓");
        } else {
            row("JSON", info.json ? verified : unknown, "✓");
            row(QObject::tr("JSON schema"), info.schemaExample ?
                QObject::tr("Example passed, enforcement unknown") : unknown, "✓");
        }
        row(QObject::tr("Tools"), info.tools ? advertised : unknown);
        row(QObject::tr("Max context"), info.context > 0 ? advertised + " " + QString::number(info.context) : unknown);
        row(QObject::tr("Allocated context"), unknown);
        QString thinking = info.advertisedThinking ? advertised : unknown;
        const bool unsupported = info.levels == QJsonArray{false};
        if (unsupported) thinking = QObject::tr("Unsupported");
        else if (!info.levels.isEmpty())
            thinking = advertised + " " + QString::fromUtf8(QJsonDocument(info.levels).toJson(QJsonDocument::Compact));
        row(QObject::tr("Thinking"), thinking, unsupported ? "✗" : "");
        row(QObject::tr("Revision"), info.revision.isEmpty() ? unknown : info.revision);
    }
    if (lines.size() == 1) return "llm = off";
    return lines.join('\n');
}

QString failure(Error error) {
    switch (error) {
    case Error::Disabled: return "llm = off";
    case Error::Authentication: case Error::Credential: return "llm_api_key_env";
    case Error::Budget: return "llm_context_size / llm_max_tokens";
    case Error::Cancelled: case Error::Consent: return QObject::tr("Cancelled");
    case Error::Timeout: return "llm_timeout";
    case Error::AmbiguousUnits: return QObject::tr("Unit classification is unclear. Please specify the units and try again.");
    case Error::ClarificationLimit: return QObject::tr("Revision limit reached. Please restate the problem.");
    case Error::CacheUnavailable: return "Catalog cache unavailable. Check disk space and permissions or retry when unlocked.";
    case Error::BackendUnavailable: return "sqlite-vec unavailable. " + QObject::tr("Check sqlite-vec with /llm status.");
    case Error::Unsupported: return QObject::tr("Unsupported reasoning mode. Try auto.");
    case Error::Redirect: return "HTTP 3xx";
    case Error::TooLarge: return "HTTP > 128 KiB";
    case Error::Truncated: return QObject::tr("Incomplete model response");
    case Error::Invalid: return QObject::tr("Invalid model response");
    default: return QObject::tr("Provider request failed");
    }
}

void Client::clearInspection() {
    inspection = {};
    armed = false;
}

void Client::beginInspection() {
    inspection = {};
    inspection.enabled = std::exchange(armed, false);
}

static QString countText(qint64 n) {
    return n < 0 ? "?" : QString::number(n);
}

void Client::record(const Request &request, const Response &response, const QString &validation,
                    qint64 elapsed, const QStringList &tokens) {
    if (response.error == Error::Cancelled) clearInspection();
    // Each round can record two classification calls and one solver call.
    if (!inspection.enabled || inspection.attempts.size() >= 3 * maxInteractiveRounds) return;
    const auto role = prefix(request.role);
    QStringList lines{"request " +
        QString::number(inspection.attempts.size() + 1) + "  " + settings.value("llm_provider") +
        "  " + role + "model = " + settings.value(role + "model")};
    if (request.operation == Operation::Chat) {
        lines << "thinking = " + settings.value(role + "thinking") +
                 "  temperature = " + settings.value("llm_temperature") +
                 "  context = " + settings.value("llm_context_size") +
                 "  max_tokens = " + (request.role == Role::Decision ?
                     QString::number(qMin(64, settings.value("llm_max_tokens").toInt())) : settings.value("llm_max_tokens"));
        const auto &refs = request.references;
        lines << QString("functions = [%1]  function_tokens_estimate = %2")
            .arg(refs.functions.tokens.join(", ")).arg(refs.functions.estimate);
        if (!refs.functions.scores.isEmpty()) lines << "function_scores = " + refs.functions.scores.join(", ");
        if (!refs.mode.isEmpty()) {
            lines << "retrieval_requested = " + settings.value("llm_retrieval_mode");
            if (!refs.details.isEmpty()) lines << refs.details;
            lines << QString("retrieval = %1  count = %2  references = [%3]  reference_tokens_estimate = %4")
                .arg(refs.mode).arg(refs.ids.size()).arg(refs.ids.join(", ")).arg(refs.estimate);
            if (!refs.reason.isEmpty()) lines << "retrieval_skip = " + refs.reason;
        }
        lines << "system = " + request.instructions;
    } else if (request.operation == Operation::SystemOne) {
        lines << (request.unitFinalists.isEmpty() ? "systemone = unit scores" : "systemone = unit choice");
        if (!request.countryHint.isEmpty()) lines << request.countryHint;
        for (auto it = response.unitScores.cbegin(); it != response.unitScores.cend(); ++it)
            lines << it.key() + " = " + QString::number(it.value(), 'g', 8);
    }
    if (!request.input.isEmpty()) {
        static const QRegularExpression unsafe(R"([\p{Cc}\p{Cf}\p{Cs}\p{Zl}\p{Zp}])");
        auto input = request.input;
        lines << "input = " + input.replace(unsafe, "�");
    }
    if (!tokens.isEmpty()) lines << "RPN = " + tokens.join(' ');
    lines << "validation = " + validation;
    lines << "round_trip_ms = " + QString::number(elapsed) +
        "  load_ms = " + countText(response.loadMs) + "  generation_ms = " + countText(response.generationMs) +
        "  validation_ms = " + countText(response.validationMs);
    auto usage = [](qint64 &sum, qint64 value) {
        if (value < 0 || sum < 0 || value > std::numeric_limits<qint64>::max() - sum) sum = -1;
        else sum += value;
        return countText(value);
    };
    lines << "input_tokens = " + usage(inspection.input, response.inputTokens) +
        "  output_tokens = " + usage(inspection.output, response.outputTokens) +
        "  total_tokens = " + usage(inspection.total, response.totalTokens);
    inspection.attempts << lines.join('\n');
}

QString Client::inspect(const QString &action) {
    if (action == "inspect on") {
        clearInspection();
        armed = true;
        return QObject::tr("Next request only. Questions may appear on screen and in scrollback.");
    }
    if (action == "inspect off") clearInspection();
    if (inspection.attempts.isEmpty()) return QObject::tr("No inspection data");
    return inspection.attempts.join("\n\n") + "\n" +
        "calls = " + QString::number(inspection.attempts.size()) + "  input_tokens = " +
        countText(inspection.input) + "  output_tokens = " + countText(inspection.output) +
        "  total_tokens = " + countText(inspection.total);
}

void Client::TokenCount::add(qint64 value) {
    if (value < 0 || value > std::numeric_limits<qint64>::max() - sum) {
        missing = true;
        return;
    }
    known = true;
    sum += value;
}

QString Client::TokenCount::display() const {
    if (!known) return missing ? "?" : "—";
    return QString::number(sum) + (missing ? "+" : "");
}

QString Client::usageReport() const {
    QStringList lines{QObject::tr("LLM Usage — Current Session"), ""};
    if (usage.isEmpty()) {
        lines << QObject::tr("No requests yet.");
        return lines.join('\n');
    }
    QList<QStringList> rows{{QObject::tr("Model"), QObject::tr("Requests"),
                             QObject::tr("Input tokens"), QObject::tr("Output tokens")}};
    Usage total;
    auto append = [&](const QString &name, const Usage &row) {
        rows.append({name, QString::number(row.requests), row.input.display(), row.output.display()});
    };
    auto combine = [](TokenCount &sum, const TokenCount &part) {
        if (part.known) sum.add(part.sum);
        if (part.missing) sum.missing = true;
    };
    for (auto it = usage.cbegin(); it != usage.cend(); ++it) {
        const auto &row = it.value();
        append(it.key().isEmpty() ? QObject::tr("Model listing") : it.key(), row);
        total.requests += row.requests;
        combine(total.input, row.input);
        combine(total.output, row.output);
    }
    append(QObject::tr("Total"), total);
    QList<qsizetype> widths(4, 0);
    for (const auto &row : std::as_const(rows))
        for (int i = 0; i < row.size(); ++i) widths[i] = qMax(widths[i], row[i].size());
    for (qsizetype index = 0; index < rows.size(); ++index) {
        const auto &row = rows.at(index);
        if (index == rows.size() - 1) lines << "";
        QString line = row.first().leftJustified(widths.first());
        for (int i = 1; i < row.size(); ++i) line += "  " + row[i].rightJustified(widths[i]);
        lines << line;
    }
    if (total.input.missing || total.output.missing)
        lines << "" << QObject::tr("? unavailable   + partial count");
    return lines.join('\n');
}

QString Client::diagnostics(const QString &action, const Wait &wait) {
    if (action == "status") return status();
    if (action == "usage") return usageReport();
    if (action == "capabilities") return capabilities();
    if (action.startsWith("inspect")) return inspect(action);
    beginInspection();
    const bool listing = action == "models";
    QStringList summary;
    if (listing) {
        const auto missing = QObject::tr("not configured");
        const auto provider = settings.value("llm_provider") == "ollama" ? "Ollama" : "OpenAI-compatible";
        const auto model = [&](Role role) {
            const auto name = settings.value(prefix(role) + "model");
            return name.isEmpty() ? missing : name;
        };
        summary << QObject::tr("Provider: %1").arg(providerConfigured ? QString(provider) : missing)
                << QObject::tr("API endpoint: %1").arg(base.isValid() ? base.toString(QUrl::FullyEncoded) : missing)
                << QObject::tr("Solver model: %1").arg(model(Role::Solver))
                << QObject::tr("Decision model: %1").arg(model(Role::Decision))
                << QObject::tr("Embedding model: %1").arg(model(Role::Embedding))
                << "";
        if (!base.isValid()) {
            summary << QObject::tr("Configure the provider and API endpoint to list available models.");
            return summary.join('\n');
        }
    } else if (!enabled()) return "llm = off";
    if (!wait || busy()) return failure(Error::Busy);
    const bool probe = action == "capabilities test";
    QList<Request> plan;
    if (listing || probe) {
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
            if (role == Role::Decision && systemOneModel(settings.value("llm_decision_model")))
                sample.operation = Operation::SystemOne;
            sample.input = "2 + 2";
            sample.instructions = "Return JSON with one integer field named answer.";
            if (probe && sample.operation == Operation::Chat)
                sample.schema = QJsonDocument::fromJson(R"({"type":"object","properties":{"answer":{"type":"integer"}},"required":["answer"],"additionalProperties":false})").object();
            plan << sample;
        }
    }
    if (plan.isEmpty()) return failure(Error::Invalid);
    const auto requested = generation;
    if (!authorizeDiagnostics(action, plan.size())) return failure(Error::Consent);
    const QDeadlineTimer deadline(settings.value("llm_timeout").toInt() * 1000);
    QScopedValueRollback resetStep(currentStep);
    int step = 0;
    for (auto &request : plan) {
        request.deadline = deadline;
        Response response;
        if (generation != requested) return failure(Error::Consent);
        const auto error = send(request, {}, [&](Response r) { response = std::move(r); }, true);
        if (error != Error::None) return prefix(request.role) + "model: " + failure(error);
        if (!listing) {
            const auto model = settings.value(prefix(request.role) + "model");
            const auto label = request.operation == Operation::Models ? QObject::tr("Model listing")
                : request.operation == Operation::Show ? QObject::tr("Reading model details for %1").arg(model)
                : request.role == Role::Embedding ? QObject::tr("Embedding model: %1").arg(model)
                : request.role == Role::Decision ? QObject::tr("Decision model: %1").arg(model)
                : QObject::tr("Solver model: %1").arg(model);
            currentStep = QString("/llm %1  [%2/%3]  %4").arg(action).arg(++step).arg(plan.size()).arg(label);
        }
        QElapsedTimer timer;
        timer.start();
        wait(*this);
        if (busy()) cancel();
        QCoreApplication::sendPostedEvents(nullptr, QEvent::DeferredDelete);
        const auto elapsed = timer.restart();
        if (request.operation == Operation::Chat && response.error == Error::None) {
            const auto actual = strictObject(response.content.toUtf8());
            if (actual.size() != 1 || actual.value("answer") != 4) response.error = Error::Invalid;
            else evidence[request.role].schemaExample = !request.schema.isEmpty();
            response.validationMs = timer.elapsed();
        }
        record(request, response, response.error == Error::None ? "OK" : failure(response.error), elapsed);
        if (response.error != Error::None) return prefix(request.role) + "model: " + failure(response.error);
        if (listing) {
            summary << QObject::tr("Available models (%1)").arg(response.models.size()) << response.models;
            return summary.join('\n');
        }
    }
    return probe ? capabilities() : solverTestAnswer;
}
}
