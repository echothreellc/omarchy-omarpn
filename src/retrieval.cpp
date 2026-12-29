#include "terminal.h"
#include "vectorcache.h"
#include <QCoreApplication>
#include <QDateTime>
#include <QElapsedTimer>
#include <algorithm>

namespace Terminal::Llm {
static constexpr int batch = 8;

static QString prefixFor(const QString &model, bool query) {
    const auto name = model.section('/', -1).section(':', 0, 0).toLower();
    if (name.startsWith("nomic-embed-text")) return query ? "search_query: " : "search_document: ";
    if (name.startsWith("e5-") || name.startsWith("multilingual-e5")) return query ? "query: " : "passage: ";
    return {};
}

static QStringList catalogDocuments(const QString &model, bool catalog, QStringList &ids,
                                    QMap<QString,QByteArray> &hashes) {
    QStringList documents;
    if (catalog) {
        for (const auto &op : Restricted::functions()) {
            ids << op.id;
            documents << prefixFor(model, false) + op.id + ". " + op.description + ". " +
                op.aliases.join(", ") + ". RPN " + op.inputs() + op.token;
        }
    } else for (const auto &e : Knowledge::library()) {
        if (!e.supported) continue;
        ids << e.id;
        documents << prefixFor(model, false) + e.id.section('.', 0, 0) + ". " +
            e.title + ". " + e.phrases.join(", ") + ". " + e.question;
    }
    for (int i = 0; i < documents.size(); ++i) hashes.insert(ids.at(i), Cache::digest(documents.at(i)));
    return documents;
}

QByteArray Client::cacheKey(bool functions) const {
    if (!canEmbed()) return {};
    return Cache::digest(QStringList{Cache::Formats{}.tag(functions), "en", settings.value("llm_provider"),
        base.toString(QUrl::FullyEncoded), settings.value("llm_embedding_model"),
        evidence.value(Role::Embedding).revision}.join(QChar(0)));
}

Error Client::search(const QString &question, bool rebuild, const Confirm &confirm, const Wait &wait,
                     Knowledge::Selection &selection, QDeadlineTimer deadline, bool examples, bool functions,
                     const QString &physicalCategory, const QString &maintenance) {
    if (!canEmbed()) return Error::Disabled;
    if (!Cache::vectorAvailable()) return Error::BackendUnavailable;
    if (busy() || !wait) return Error::Busy;
    if (question.toUtf8().size() > 8192) return Error::Budget;
    const auto requested = generation;
    const auto model = settings.value("llm_embedding_model");
    const auto revision = evidence.value(Role::Embedding).revision;
    const auto beforeConsent = deadline.remainingTime();
    if (!question.isEmpty() && !authorize(confirm, true)) return Error::Consent;
    deadline.setRemainingTime(beforeConsent);
    auto embed = [&](const QStringList &inputs, Response &response, bool building) {
        if (requested != generation) return Error::Cancelled;
        if (deadline.hasExpired()) return Error::Timeout;
        if (reserveEmbedding && !reserveEmbedding()) return Error::Budget;
        Request request;
        request.role = Role::Embedding;
        request.operation = Operation::Embed;
        request.batch = inputs;
        request.deadline = deadline;
        // Only bundled references bypass the private question prompt.
        QElapsedTimer timer;
        timer.start();
        auto error = send(request, {}, [&](Response r) { response = std::move(r); }, true);
        if (error != Error::None) return error;
        wait(*this);
        if (busy()) cancel();
        QCoreApplication::sendPostedEvents(nullptr, QEvent::DeferredDelete);
        if (embeddingAttempt) embeddingAttempt(building, timer.elapsed(), response);
        return requested == generation ? response.error : Error::Cancelled;
    };
    Cache::Lease leases[2];
    // Open both before waiting so a concurrent rebuild can satisfy both.
    if ((examples && !leases[0].open(cacheKey())) ||
        (functions && !leases[1].open(cacheKey(true)))) return Error::CacheUnavailable;
    for (bool catalog : {false, true}) {
        if (catalog ? !functions : !examples) continue;
        auto &active = catalog ? functionIndex : index;
        Index next;
        next.revision = revision;
        QMap<QString,QByteArray> hashes;
        const auto documents = catalogDocuments(model, catalog, next.ids, hashes);
        if (documents.isEmpty() || documents.size() > 1024) return Error::Invalid;
        const auto key = cacheKey(catalog);
        auto &lease = leases[catalog];
        if (!lease.acquire(deadline, [this] {
                if (progress) progress(QObject::tr("Waiting for another retrieval build."));
            })) return deadline.hasExpired() ? Error::Timeout : Error::CacheUnavailable;
        Cache::Snapshot snapshot;
        if (!Cache::read(key, hashes, snapshot)) {
            active = {};
            return Error::CacheUnavailable;
        }
        const bool force = rebuild && !lease.refreshed();
        if (force) snapshot = {};
        QStringList missing, ids;
        for (int i = 0; i < documents.size(); ++i) {
            const auto &id = next.ids.at(i);
            if (snapshot.rows.contains(id)) continue;
            missing << documents.at(i);
            ids << id;
        }
        next.hits = snapshot.rows.size();
        next.misses = missing.size();
        next.stale = snapshot.stale;
        next.invalidation = force ? "forced" : snapshot.dirty ? snapshot.reason : next.misses ? "missing" : "none";
        QElapsedTimer building;
        building.start();
        const int calls = (missing.size() + batch - 1) / batch;
        if (calls && question.isEmpty() && needsDiagnosticConsent()) {
            // A cache hit needs no approval. Avoid holding writer leases while
            // the user decides, then reread both catalogs in case they changed.
            for (auto &held : leases) held.release();
            const auto remaining = deadline.remainingTime();
            const auto count = [](int n) { return (n + batch - 1) / batch; };
            const auto &library = Knowledge::library();
            const int total = count(std::count_if(library.begin(), library.end(),
                                                  [](const auto &entry) { return entry.supported; })) +
                              count(Restricted::functions().size());
            if (maintenance.isEmpty() || !authorizeDiagnostics("retrieval " + maintenance, total, {}, true))
                return Error::Consent;
            deadline.setRemainingTime(remaining);
            return search(question, rebuild, confirm, wait, selection, deadline, examples, functions,
                          physicalCategory, maintenance);
        }
        next.dimension = snapshot.rows.isEmpty() ? 0 : snapshot.rows.first().size();
        for (int i = 0; i < missing.size(); i += batch) {
            if (progress)
                progress(QObject::tr("Indexing batch %1 of %2. Ctrl+C or Esc cancels.").arg(i / batch + 1).arg(calls) +
                         (catalog ? " [functions]" : " [examples]"));
            Response response;
            const auto inputs = missing.mid(i, batch);
            if (!lease.current(key)) return Error::CacheUnavailable;
            auto error = embed(inputs, response, true);
            if (error != Error::None) return error;
            if (next.dimension && response.dimension != next.dimension) {
                if (!rebuild && i == 0) {
                    for (auto &held : leases) held.release();
                    return search(question, true, confirm, wait, selection, deadline, examples, functions, physicalCategory, maintenance);
                }
                return Error::Invalid;
            }
            next.dimension = response.dimension;
            for (int j = 0; j < inputs.size(); ++j)
                snapshot.rows.insert(ids.at(i + j), response.vectors.mid(j * next.dimension, next.dimension));
        }
        for (const auto &id : std::as_const(next.ids)) next.values.append(snapshot.rows.value(id));
        next.rebuilt = calls ? QDateTime::currentDateTimeUtc().toString(Qt::ISODate) : snapshot.rebuilt;
        if ((calls || snapshot.dirty) && !Cache::save(key, hashes, next, &lease)) {
            active = {};
            return Error::CacheUnavailable;
        }
        if (calls) next.buildMs = building.elapsed();
        else if (active.rebuilt == next.rebuilt) next.buildMs = active.buildMs;
        active = std::move(next);
    }
    // Maintenance is best effort. A busy writer must not invalidate a usable index.
    Cache::maintain({cacheKey(), cacheKey(true)}, settings.value("llm_cache_days").toInt(),
                    QDateTime::currentSecsSinceEpoch(), settings.value("llm_cache_mib").toLongLong() * 1024 * 1024);
    databaseBytes = Cache::fileSize();
    for (auto &held : leases) held.release();
    if (question.isEmpty()) return Error::None;
    QElapsedTimer timer;
    timer.start();
    Response response;
    if (progress) progress("Embedding");
    auto error = embed({prefixFor(model, true) + question}, response, false);
    if (error != Error::None) return error;
    if ((examples && response.dimension != index.dimension) ||
        (functions && response.dimension != functionIndex.dimension)) {
        index = functionIndex = {};
        databaseBytes = -1;
        if (!Cache::clear(cacheKey()) || !Cache::clear(cacheKey(true))) return Error::CacheUnavailable;
        return Error::Invalid;
    }
    const auto elapsed = timer.restart();
    // Both catalogs use the same query vector. Never persist it.
    const auto candidates = examples ? Cache::rank(index, response.vectors) : QList<Candidate>{};
    const auto ranked = functions ? Cache::rank(functionIndex, response.vectors) : QList<Candidate>{};
    if ((examples && candidates.isEmpty()) || (functions && ranked.isEmpty())) return Error::BackendUnavailable;
    const auto micros = timer.nsecsElapsed() / 1000;
    if (observeRanking) observeRanking(candidates);
    const int budget = settings.value("llm_retrieval_budget").toInt();
    const bool hybrid = selection.mode == "hybrid";
    const bool diagnostic = selection.mode.isEmpty();
    if (examples) selection = choose(candidates, question, hybrid, budget, model, nullptr, physicalCategory);
    for (const auto &item : ranked) selection.functionScores.insert(item.id, item.score);
    if (diagnostic) {
        for (const auto &item : ranked.mid(0, 6))
            selection.details += QString("\nfunction %1 %2").arg(item.id).arg(item.score, 0, 'f', 4);
        const auto suggested = Knowledge::discover(question, selection.functionScores, Knowledge::FunctionMode::Dynamic, "DEG");
        selection.details += "\nfunction_candidates = " + suggested.tokens.join(", ");
        const auto alternate = choose(candidates, question, true, budget, model);
        selection.details += "\n" + alternate.details + "\nhybrid_selected = " +
            alternate.ids.join(", ") + " " + alternate.reason + "\n" + alternate.hints.join("");
    }
    selection.searchUs = micros;
    selection.details.prepend(QString("embedding_model = %1  cache = disk  embedding_ms = %2  search_us = %3  candidates = %4\n")
        .arg(model).arg(elapsed).arg(micros).arg(candidates.size()));
    return Error::None;
}

QString Client::retrieval(const QString &action, const QString &question, const Confirm &confirm, const Wait &wait) {
    if (action == "prune") {
        if (!canEmbed()) return failure(Error::Disabled);
        const auto before = Cache::fileSize();
        int removed = 0;
        const QList<QByteArray> active{cacheKey(), cacheKey(true)};
        if (!Cache::maintain(active, settings.value("llm_cache_days").toInt(), QDateTime::currentSecsSinceEpoch(),
                             settings.value("llm_cache_mib").toLongLong() * 1024 * 1024, &removed))
            return failure(Error::CacheUnavailable);
        databaseBytes = Cache::fileSize();
        return QString("namespaces_removed = %1\nbytes_reclaimed = %2").arg(removed)
            .arg(std::max<qint64>(0, before - databaseBytes));
    }
    if (action == "verify") {
        if (!canEmbed()) return failure(Error::Disabled);
        QStringList report;
        for (bool functions : {false,true}) {
            QStringList ids;
            QMap<QString,QByteArray> hashes;
            catalogDocuments(settings.value("llm_embedding_model"), functions, ids, hashes);
            Cache::Snapshot snapshot;
            const auto state = Cache::verify(cacheKey(functions), hashes, snapshot);
            if (state == Cache::Health::Unavailable) return failure(Error::CacheUnavailable);
            if (state == Cache::Health::Unsupported) return "verify = unsupported schema";
            if (state == Cache::Health::Corrupt) return "verify = structural corruption";
            report << QString("%1 = %2  valid = %3/%4  stale = %5")
                .arg(functions ? "functions" : "examples", state == Cache::Health::Healthy ? "healthy" : "repair needed")
                .arg(snapshot.rows.size()).arg(ids.size()).arg(snapshot.stale);
        }
        return report.join('\n');
    }
    const auto probeKey = Cache::digest("probe1:" + QString::fromLatin1(cacheKey().toHex()));
    if (action == "probe") {
        if (!canEmbed()) return failure(Error::Disabled);
        if (busy() || !wait) return failure(Error::Busy);
        if (!evidence.value(Role::Embedding).revision.isEmpty()) return "probe = revision available";
        const auto requested = generation;
        const auto model = settings.value("llm_embedding_model");
        const auto sample = prefixFor(model, false) + "OmaRPN. A square has four equal sides.";
        if (!authorizeDiagnostics("retrieval probe", 1, sample)) return failure(Error::Consent);
        Request req;
        req.role = Role::Embedding;
        req.operation = Operation::Embed;
        req.batch = {sample};
        req.deadline = QDeadlineTimer(settings.value("llm_timeout").toInt() * 1000);
        const QMap<QString,QByteArray> hashes{{"probe", Cache::digest(req.batch.first())}};
        Cache::Lease probe;
        if (!probe.open(probeKey) || !probe.acquire(req.deadline)) return failure(Error::CacheUnavailable);
        Cache::Snapshot previous;
        if (!Cache::read(probeKey, hashes, previous)) return failure(Error::CacheUnavailable);
        Response reply;
        const auto error = send(req, {}, [&](Response r) { reply = std::move(r); }, true);
        if (error != Error::None) return failure(error);
        wait(*this);
        if (busy()) cancel();
        if (generation != requested) return failure(Error::Cancelled);
        if (reply.error != Error::None) return failure(reply.error);
        if (previous.rows.isEmpty()) {
            Index sample;
            sample.ids = {"probe"};
            sample.values = reply.vectors;
            sample.dimension = reply.dimension;
            return Cache::save(probeKey, hashes, sample, &probe) ? "probe = recorded" : failure(Error::CacheUnavailable);
        }
        Cache::maintain({probeKey, cacheKey(), cacheKey(true)}, settings.value("llm_cache_days").toInt(),
                        QDateTime::currentSecsSinceEpoch(), settings.value("llm_cache_mib").toLongLong() * 1024 * 1024);
        const auto &saved = previous.rows.first();
        double squared = 0;
        if (saved.size() == reply.vectors.size()) {
            for (int i = 0; i < saved.size(); ++i) {
                const double delta = saved[i] - reply.vectors[i];
                squared += delta * delta;
            }
            if (squared <= 0.0001) return "probe = match";
        }
        return "probe = model change suspected";
    }
    if (action == "clear") {
        const auto key = cacheKey();
        if (key.isEmpty() && (!confirm || !confirm(QObject::tr("Clear all cached catalog vectors?"))))
            return statusLocal();
        index = functionIndex = {};
        databaseBytes = -1;
        if (!Cache::clear(key) || (!key.isEmpty() && (!Cache::clear(cacheKey(true)) || !Cache::clear(probeKey)))) return failure(Error::CacheUnavailable);
    } else if (action != "status") {
        if (action == "test" && question.trimmed().isEmpty()) return "/llm retrieval test TEXT";
        Knowledge::Selection selection;
        const auto error = search(question, action == "rebuild", confirm, wait, selection,
                                  QDeadlineTimer(settings.value("llm_timeout").toInt() * 1000), true, true, {}, action);
        if (error == Error::TooLarge) return "llm_embedding_model: HTTP response exceeds embedding budget";
        if (error != Error::None) return "llm_embedding_model: " + failure(error);
        if (!question.isEmpty())
            return selection.details + "\nselected = " + selection.ids.join(", ") +
                QString("\nreference_tokens_estimate = %1  %2\n").arg(selection.estimate).arg(selection.reason) +
                selection.hints.join("");
    }
    return statusLocal();
}

QString Client::statusLocal() const {
    const auto revision = evidence.value(Role::Embedding).revision;
    const auto stats = [](const QString &name, const Index &catalog) {
        if (catalog.invalidation.isEmpty()) return "\n" + name + "_stats = unknown";
        return QString("\n%1_hits = %2  misses = %3  stale = %4  invalidation = %5"
                       "\n%1_rebuilt = %6  build_ms = %7")
            .arg(name).arg(catalog.hits).arg(catalog.misses).arg(catalog.stale)
            .arg(catalog.invalidation, catalog.rebuilt.isEmpty() ? "unknown" : catalog.rebuilt,
                 catalog.buildMs < 0 ? "unknown" : QString::number(catalog.buildMs));
    };
    const auto calls = [](int size) { return (size + batch - 1) / batch; };
    const auto &entries = Knowledge::library();
    const int documents = std::count_if(entries.begin(), entries.end(), [](const auto &e) { return e.supported; });
    return QString("llm_embedding_model = %1\nrevision = %2\ncache = disk\nbackend = %9\n"
                   "status = %3\nentries = %4/%5\ndimensions = %6\nbytes = %7\nrebuilt = %8")
        .arg(settings.value("llm_embedding_model"), revision.isEmpty() ? "unknown" : revision,
             !canEmbed() ? "disabled" : index.ids.isEmpty() ? "not initialized" : "ready")
        .arg(index.ids.size()).arg(Knowledge::library().size()).arg(index.dimension)
        .arg((index.values.size() + functionIndex.values.size()) * sizeof(float)).arg(index.rebuilt)
        .arg(Cache::vectorAvailable() ? "sqlite-vec" : "sqlite-vec unavailable") +
        QString("\nfunctions = %1/%2").arg(functionIndex.ids.size()).arg(Restricted::functions().size()) +
        "\npending = " + QString::number(documents - index.ids.size()) +
        "\nschema = " + (databaseBytes < 0 ? QString("unknown") : QString::number(Cache::schemaVersion)) +
        "\nbudget_mib = " + settings.value("llm_cache_mib") +
        "\nretention_days = " + settings.value("llm_cache_days") +
        "\ndatabase_bytes = " + (databaseBytes < 0 ? QString("unknown") : QString::number(databaseBytes)) +
        "\nfingerprint = " + (canEmbed() ? QString::fromLatin1(cacheKey().toHex()) : QString("unknown")) +
        "\nrebuild_requests = " + QString::number(calls(documents) + calls(Restricted::functions().size())) +
        stats("examples", index) + stats("functions", functionIndex);
}
}

namespace Terminal::Llm {
Knowledge::Selection choose(const QList<Candidate> &ranked, const QString &question, bool hybrid,
                            int budget, const QString &model, QList<Candidate> *ordered,
                            const QString &physicalCategory) {
    Knowledge::Selection result;
    result.mode = hybrid ? "hybrid" : "semantic";
    const auto text = Knowledge::normalize(question);
    const auto matches = [&](const QString &phrase) { return text.contains(" " + phrase + " "); };
    QMap<QString, const Knowledge::Entry *> entries;
    // SQLite-vec returns every score. Only compatible examples compete for
    // first and second place, before hybrid bonuses and the ambiguity check.
    for (const auto &e : Knowledge::library())
        if (e.supported && (physicalCategory.isEmpty() || e.category == physicalCategory))
            entries.insert(e.id, &e);
    QList<Candidate> candidates;
    QStringList excluded;
    for (auto item : ranked) {
        const auto e = entries.value(item.id);
        if (!e) continue;
        if (hybrid) {
            if (std::any_of(e->excluded.begin(), e->excluded.end(), matches)) {
                excluded << item.id;
                continue;
            }
            for (const auto &phrase : e->phrases)
                if (matches(phrase)) item.bonus = qMax(item.bonus, qMin(.16, .04 * (1 + phrase.count(' '))));
        }
        candidates << item;
    }
    auto total = [](const Candidate &item) { return item.score + item.bonus; };
    std::sort(candidates.begin(), candidates.end(), [&](const auto &a, const auto &b) {
        return total(a) == total(b) ? a.id < b.id : total(a) > total(b);
    });
    if (ordered) *ordered = candidates;
    const bool nomic = model.section('/', -1).startsWith("nomic-embed-text");
    double minimum = .65, margin = .03;
    if (nomic && hybrid) {
        minimum = .55;
        margin = .04;
    } else if (nomic && !physicalCategory.isEmpty()) {
        minimum = .62;
        margin = .015;
    } else if (nomic) {
        margin = .025;
    }
    result.details = QString("%1  minimum = %2  margin = %3").arg(result.mode).arg(minimum).arg(margin);
    if (!physicalCategory.isEmpty())
        result.details += QString("  category = %1  eligible = %2").arg(physicalCategory).arg(candidates.size());
    for (const auto &c : candidates.mid(0, 4))
        result.details += QString("\n%1  %2  keyword +%3").arg(c.id).arg(c.score, 0, 'f', 5).arg(c.bonus);
    if (!excluded.isEmpty()) result.details += "\nexcluded = " + excluded.join(", ");
    if (!physicalCategory.isEmpty() && entries.isEmpty()) result.reason = "no category examples";
    else if (candidates.isEmpty() || candidates.first().score < minimum) result.reason = "low similarity";
    else if (candidates.size() > 1 && total(candidates[0]) - total(candidates[1]) < margin)
        result.reason = "ambiguous";
    else {
        const auto &best = candidates.first();
        const auto hint = entries.value(best.id)->hint();
        if (hint.toUtf8().size() > budget) result.reason = "reference budget";
        else {
            result.ids << best.id;
            result.hints << hint;
            result.estimate = hint.toUtf8().size();
        }
    }
    return result;
}
}
