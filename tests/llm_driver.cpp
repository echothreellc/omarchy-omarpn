// Private pipe protocol for bin/llm-test. Keep provider access in the same
// Qt adapter as /ask. The parent checks the plan and journals each call.
#include "terminal.h"
#include "llm_interpretation.h"
#include "vectorcache.h"
#include <QCoreApplication>
#include <QElapsedTimer>
#include <QFileInfo>
#include <QJsonDocument>
#include <QLocale>
#include <QRegularExpression>
#include <QThread>
#include <QTemporaryDir>
#include <iostream>

using namespace Terminal;
using namespace Terminal::Llm;

static void emitObject(const QJsonObject &object) {
    std::cout << QJsonDocument(object).toJson(QJsonDocument::Compact).constData() << std::endl;
}

static QJsonObject receive() {
    std::string line;
    if (!std::getline(std::cin, line)) return {};
    return strictObject(QByteArray::fromStdString(line));
}

static bool reserve() {
    emitObject({{"reserve", true}});
    return receive().value("approved").toBool();
}

static void waitForClient(Client &client) {
    while (client.busy()) {
        QCoreApplication::processEvents();
        if (client.busy()) QThread::msleep(2);
    }
}

static QString errorName(Error error) {
    switch (error) {
    case Error::None: return "none";
    case Error::Invalid: return "invalid";
    case Error::AmbiguousUnits: return "ambiguous_units";
    case Error::ClarificationLimit: return "clarification_limit";
    case Error::Timeout: return "timeout";
    case Error::Authentication: case Error::Credential: return "authentication";
    case Error::Budget: return "budget";
    case Error::Truncated: return "truncated";
    case Error::Unsupported: return "unsupported_setting";
    default: return "provider_failure";
    }
}

static QJsonObject evaluateCase(Config &config, const QJsonObject &job) {
    Backend engine;
    if (job.value("radians").toBool()) engine.press("rad");
    const auto before = engine.saveWithHistory();
    QString sink;
    QTextStream output(&sink);
    Workspace workspace(engine, config, output, output, false);
    if (job.contains("policy")) {
        const auto policy = job.value("policy").toString();
        if (policy == "base") workspace.benchmarkFunctions = Knowledge::FunctionMode::Base;
        else if (policy == "full") workspace.benchmarkFunctions = Knowledge::FunctionMode::Full;
        else if (policy == "dynamic") workspace.benchmarkFunctions = Knowledge::FunctionMode::Dynamic;
        else return {};
        workspace.benchmarkSkipExamples = !job.value("examples").toBool();
    }
#ifdef OMARPN_PAIRED_DRIVER
    workspace.benchmarkInterpretation = job.value("structured").toBool();
    config.saved.insert("benchmark_base_guide", job.value("base_guide").toBool() ? "on" : "off");
    if (workspace.benchmarkInterpretation)
        workspace.benchmarkSchema = job.value("generation_schema").toObject();
    QElapsedTimer solverTime;
    workspace.storyProgress = [&](int, int) { solverTime.start(); };
#endif
    QJsonArray decisions;
    workspace.decisionAttempt = [&](const QString &status, const Response &r, qint64 ms) {
        decisions.append(QJsonObject{{"status",status},{"input",r.inputTokens},{"output",r.outputTokens},
                    {"load_ms",r.loadMs},{"ms",ms},{"error",errorName(r.error)}});
    };
    workspace.reserveStoryCall = reserve;
    workspace.llm.reserveEmbedding = reserve;
    QJsonArray embeddings;
    workspace.llm.embeddingAttempt = [&](bool build, qint64 ms, const Response &response) {
        embeddings.append(QJsonObject{{"index", build}, {"ms", ms}, {"load_ms", response.loadMs},
                                      {"input", response.inputTokens}});
    };
    workspace.confirmModel = [](const QString &) { return true; };
    workspace.waitForModel = waitForClient;
    const auto answers = job.value("answers").toArray();
    int asked = 0;
    bool exhausted = false;
    if (!answers.isEmpty()) {
        workspace.clarifyStory = [&](const QString &, const QString &question) -> std::optional<QString> {
            if (asked >= answers.size()) {
                exhausted = true;
                return {};
            }
            return question + " " + answers.at(asked++).toString();
        };
    }
    const bool quality = job.value("quality").toBool();
    QJsonArray calls;
    QStringList advertised;
    workspace.storyAttempt = [&](const QString &status, const Response &r, const Knowledge::Selection &refs) {
        advertised = refs.functions.tokens;
        QJsonObject attempt{{"status", status}, {"input", r.inputTokens},
            {"output", r.outputTokens}, {"total", r.totalTokens}, {"load_ms", r.loadMs},
            {"generation_ms", r.generationMs}, {"references", QJsonArray::fromStringList(refs.ids)},
            {"functions", QJsonArray::fromStringList(advertised)}, {"function_estimate", refs.functions.estimate},
            {"mode", refs.mode}, {"search_us", refs.searchUs}, {"reference_estimate", refs.estimate}, {"skip", refs.reason}};
        if (quality) {
            attempt.insert("ranking", refs.details);
            // Retain the distinction being asked about, never the model's reply.
            const auto text = r.content.toLower();
            attempt.insert("gallons", text.contains("imperial") &&
                           text.contains(QRegularExpression(R"(\b(?:us|u\.s|united states)\b)")));
        }
#ifdef OMARPN_PAIRED_DRIVER
        attempt.insert("ms", solverTime.elapsed());
        if (workspace.benchmarkInterpretation && status == "invalid JSON contract") {
            QString reason;
            Interpretation::parse(r.content, &reason);
            attempt.insert("contract_error", reason);
        }
        if (workspace.benchmarkInterpretation && status == "OK") {
            const auto parsed = Interpretation::parse(r.content);
            attempt.insert("quantities", QJsonArray::fromStringList(parsed.quantities));
            attempt.insert("formula", parsed.tokens.join(' '));
            attempt.insert("target", parsed.target);
        }
#endif
        calls.append(attempt);
    };
    QElapsedTimer timer;
    timer.start();
    Solution result;
    try {
        result = workspace.solveStory(job.value("question").toString());
    } catch (const std::invalid_argument &) {
        // Preserve isolation and fail the trial on a unary quantity exception.
        workspace.discardStory();
        result.error = Error::Invalid;
        calls.append(QJsonObject{{"status","evaluator_error"}});
    }
    const auto elapsed = timer.elapsed();
    const auto kind = result.outcome == Outcome::Solved ? "solved" :
        result.outcome == Outcome::Unsupported ? "unsupported" :
        result.outcome == Outcome::Clarification ? "clarification" : "failed";
    QJsonObject row{{"outcome",kind}, {"error",errorName(result.error)}, {"attempts",calls}, {"embeddings",embeddings},
                    {"elapsed_ms",elapsed}};
    row.insert("decisions", decisions);
    row.insert("decision", decisions.isEmpty() ? QJsonObject{} : decisions.last().toObject());
    row.insert("answered", asked);
    if (result.outcome == Outcome::Clarification && !decisions.isEmpty() &&
        decisions.last().toObject().value("status") == "unspecified_gallon")
        row.insert("gallon_clarification", true);
    if (exhausted) {
        // The fixture ran out of answers. This is a solver miss, not a transport failure.
        row.insert("outcome", "clarification");
        row.insert("error", "clarification_limit");
    }
    if (result.id) {
        // Never score rounded display text or accept a result into a session.
        const auto checked = Restricted::Calculation::evaluate(Restricted::Profile::Story, result.tokens, {}, QDeadlineTimer::Forever, advertised, engine.degrees() ? 360 : 0, true);
        // Only validated numeric tokens can be compared with example literals.
        QJsonArray numbers;
        for (const auto &token : result.tokens)
            if (token.size() && token.back().isDigit()) numbers.append(token);
#ifdef OMARPN_PAIRED_DRIVER
        row.insert("expression", result.tokens.join(' '));
        row.insert("result_unit", checked.unit());
#endif
        row.insert("numbers", numbers);
        row.insert("value", checked.fullText());
        row.insert("unit", checked.unit().isEmpty() ? result.unit : checked.unit());
        row.insert("verified", !checked.unit().isEmpty());
    }
    workspace.discardStory();
    row.insert("isolated", engine.saveWithHistory() == before && engine.results().isEmpty() &&
               workspace.sessions.history().lines.isEmpty());
    return row;
}

// Offline contract inspection, before provider or engine initialization.
static int interpretation() {
    while (true) {
        const auto job = receive();
        if (job.isEmpty()) return 0;
        if (job.contains("reply")) {
            const auto reply = Interpretation::parse(job.value("reply").toString());
            if (reply.outcome == Outcome::Failed) {
                emitObject({{"kind","invalid"}});
            } else if (reply.outcome == Outcome::Solved && job.contains("question")) {
                emitObject(Interpretation::validate(reply, job.value("question").toString(),
                    job.value("category").toString(), job.value("angle").toString("DEG")));
            } else if (reply.outcome == Outcome::Solved) {
                emitObject({{"kind", reply.quantities.isEmpty() ? "scalar" : "structured"},
                            {"quantities", QJsonArray::fromStringList(reply.quantities)},
                            {"tokens", QJsonArray::fromStringList(reply.tokens)}, {"target", reply.target}});
            } else {
                emitObject({{"kind", reply.outcome == Outcome::Clarification ? "clarification" : "unsupported"},
                            {"text",reply.text}});
            }
        } else {
            Knowledge::Selection selected;
            for (const auto &id : job.value("ids").toArray()) selected.ids << id.toString();
            const auto request = Interpretation::request(job.value("question").toString(), selected,
                job.value("category").toString(), job.value("angle").toString("DEG"), job.value("budget").toInt(512));
            emitObject({{"input",request.input}, {"instructions",request.instructions},
                        {"ids",QJsonArray::fromStringList(request.references.ids)},
                        {"hints",QJsonArray::fromStringList(request.references.hints)},
                        {"estimate",request.references.estimate}});
        }
    }
}

int main(int argc, char **argv) {
    QCoreApplication app(argc, argv);
    if (app.arguments().contains("--11g")) return interpretation();
    if (app.arguments().contains("--check-vec")) return Terminal::Llm::Cache::vectorAvailable() ? 0 : 77;
    if (app.arguments().contains("--locale")) {
        const auto locale = QLocale::system();
        emitObject({{"language", locale.language() == QLocale::C ? "C" : locale.name()},
                    {"country", QLocale::territoryToString(locale.territory())},
                    {"countryCode", QLocale::territoryToCode(locale.territory())},
                    {"currency", locale.currencySymbol(QLocale::CurrencyIsoCode)}});
        return 0;
    }
    QTemporaryDir cache;
    if (!cache.isValid()) return 2;
    // SQLite opens the cache with NOFOLLOW. macOS TMPDIR can start with /var.
    const auto cachePath = QFileInfo(cache.path()).canonicalFilePath();
    if (cachePath.isEmpty() || !qputenv("XDG_CACHE_HOME", cachePath.toUtf8())) return 2;
    Config config;
    QString sink;
    QTextStream errors(&sink);
    if (!config.read(errors) || !sink.isEmpty()) return 2;
    config.saved.remove("llm_decision_model");
    config.assign("llm_share_country", "off"); // Keep curated runs independent of the host locale.
    config.assign("llm_share_currency", "off");
    const auto options = receive();
    if (options.isEmpty()) return 2;
    const auto originalProvider = config.value("llm_provider");
    const auto originalUrl = endpoint(config.value("llm_url"));
    for (auto it = options.constBegin(); it != options.constEnd(); ++it) {
        if (it.key() == "init") continue;
        if (!QStringList{"llm_url", "llm_provider", "llm_model", "llm_embedding_model", "llm_thinking", "llm_max_tokens", "llm_temperature"}.contains(it.key()) ||
            !config.assign(it.key(), it.value().toString())) return 2;
    }
    if (originalProvider != config.value("llm_provider") || originalUrl != endpoint(config.value("llm_url")))
        config.saved.remove("llm_api_key_env");
    QJsonObject settings{{"prompt_revision",promptRevision}, {"schema_revision",schemaRevision},
                         {"catalog_revision",catalogRevision}, {"library_revision",Knowledge::revision}};
    for (const auto &key : {"provider","model","context_size","temperature","max_tokens","thinking",
                            "timeout","keep_alive","embedding_keep_alive","retrieval_count","retrieval_budget"})
        settings.insert(key, config.value(QString("llm_") + key));
    settings.insert("url", endpoint(config.value("llm_url")).toString());
    settings.insert("network_http", networkHttp(endpoint(config.value("llm_url"))));
    settings.insert("embedding_model", config.value("llm_embedding_model"));
    settings.insert("function_count", int(Restricted::functions().size()));
    if (options.value("init").toString() == "quality")
        settings.insert("locale", QLocale::system().name());
#ifdef OMARPN_PAIRED_DRIVER
    settings.insert("generation_schema_supported", true);
    settings.insert("guide_extra", Knowledge::percentageExamples());
    settings.insert("interpretation_prompt", Interpretation::promptRevision);
    settings.insert("interpretation_schema", Interpretation::schemaRevision);
#endif
    emitObject(settings);
    Client retrieval(config);
    retrieval.reserveEmbedding = reserve;
    while (true) {
        const auto job = receive();
        if (job.isEmpty()) break;
        if (job.contains("retrieve")) {
            QJsonObject result;
            const auto query = job.value("retrieve").toString();
            retrieval.observeRanking = [&](const QList<Candidate> &ranking) {
                for (bool hybrid : {false, true}) {
                    QList<Candidate> order;
                    const auto selected = choose(ranking, query, hybrid, 512, config.value("llm_embedding_model"), &order);
                    QJsonArray rows;
                    for (const auto &item : order.mid(0, 4))
                        rows.append(QJsonArray{item.id, item.score, item.bonus});
                    result.insert(selected.mode, rows);
                    result.insert(selected.mode + "_selected", selected.ids.value(0));
                }
            };
            retrieval.retrieval("test", query, [](const QString &) { return true; }, waitForClient);
            retrieval.observeRanking = {};
            emitObject(result);
            continue;
        }
        if (job.contains("reference")) {
            QStringList tokens;
            for (const auto &token : job.value("reference").toArray()) tokens << token.toString();
            emitObject({{"value",Restricted::Calculation::evaluate(Restricted::Profile::Story, tokens).fullText()}});
            continue;
        }
        if (job.contains("list")) {
            Client client(config);
            Request list;
            list.operation = Operation::Models;
            Response result;
            if (!reserve()) return 2;
            auto error = client.start(list, [](const QString &) { return true; }, [&](Response r) { result = std::move(r); });
            if (error == Error::None) waitForClient(client);
            QJsonObject models;
            for (const auto &model : std::as_const(result.models)) models.insert(model, result.revisions.value(model));
            QJsonObject quantization;
            for (auto i = result.quantization.cbegin(); i != result.quantization.cend(); ++i)
                quantization.insert(i.key(), i.value());
            emitObject({{"models",models}, {"quantization",quantization}, {"error",errorName(error == Error::None ? result.error : error)}});
            continue;
        }
        config.saved.remove("llm_decision_model");
        if (job.contains("decision") && (!config.assign("llm_decision_model", job.value("decision").toString()) ||
            !config.assign("llm_decision_thinking","off"))) return 2;
        if (!config.assign("llm_model", job.value("model").toString())) return 2;
        // Solver-only baselines bypass the interactive mode registry.
        const auto mode = job.value("mode").toString();
        if (mode == "off") config.saved.insert("llm_retrieval_mode", mode);
        else if (!config.assign("llm_retrieval_mode", mode)) return 2;
        if (!config.assign("llm_retrieval_fallback", "error")) return 2;
        if (job.value("quality").toBool() &&
            (!config.assign("llm_share_country", job.value("country").toString()) ||
             !config.assign("llm_share_currency", job.value("currency").toString()))) return 2;
        emitObject(evaluateCase(config, job));
    }
}
