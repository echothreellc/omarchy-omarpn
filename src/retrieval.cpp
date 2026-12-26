#include "terminal.h"
#include "vectorcache.h"
#include <QCoreApplication>
#include <QDateTime>
#include <QElapsedTimer>
#include <algorithm>
#include <numeric>

namespace Terminal::Llm {
QList<Candidate> rank(const Index &index, const QList<float> &query) {
    QList<Candidate> result;
    if (query.isEmpty() || query.size() != index.dimension ||
        index.values.size() != index.ids.size() * query.size()) return result;
    auto row = index.values.cbegin();
    for (const auto &id : index.ids) {
        result.append({id, std::inner_product(query.cbegin(), query.cend(), row, 0.)});
        row += query.size();
    }
    std::sort(result.begin(), result.end(), [](const auto &a, const auto &b) {
        return a.score == b.score ? a.id < b.id : a.score > b.score;
    });
    return result;
}

static QString prefixFor(const QString &model, bool query) {
    const auto name = model.section('/', -1).section(':', 0, 0).toLower();
    if (name.startsWith("nomic-embed-text")) return query ? "search_query: " : "search_document: ";
    if (name.startsWith("e5-") || name.startsWith("multilingual-e5")) return query ? "query: " : "passage: ";
    return {};
}

QByteArray Client::cacheKey() const {
    if (!canEmbed()) return {};
    return Cache::digest(QStringList{"format1", "en", settings.value("llm_provider"),
        base.toString(QUrl::FullyEncoded), settings.value("llm_embedding_model"),
        evidence.value(Role::Embedding).revision}.join(QChar(0)));
}

Error Client::search(const QString &question, bool rebuild, const Confirm &confirm, const Wait &wait,
                     Knowledge::Selection &selection, QDeadlineTimer deadline) {
    if (settings.value("llm_retrieval_backend") == "sqlite-vec") return Error::BackendUnavailable;
    if (!canEmbed()) return Error::Disabled;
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
        // The batch or private query was approved before entering this loop.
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
    const bool persistent = settings.value("llm_retrieval_cache") == "sqlite";
    if (persistent || rebuild || index.ids.isEmpty() || index.revision != revision) {
        Index next;
        next.revision = revision;
        QStringList documents;
        for (const auto &e : Knowledge::library()) {
            if (!e.supported) continue;
            next.ids << e.id;
            documents << prefixFor(model, false) + e.id.section('.', 0, 0) + ". " +
                e.title + ". " + e.phrases.join(", ") + ". " + e.question;
        }
        if (documents.isEmpty() || documents.size() > 1024) return Error::Invalid;
        const auto key = cacheKey();
        QMap<QString, QByteArray> hashes;
        for (int i = 0; i < documents.size(); ++i) hashes.insert(next.ids.at(i), Cache::digest(documents.at(i)));
        Cache::Snapshot snapshot;
        bool store = persistent && Cache::read(key, hashes, snapshot);
        if (rebuild) snapshot = {};
        if (persistent && !store && !rebuild && index.revision == revision && index.ids == next.ids)
            for (int i = 0; i < index.ids.size(); ++i)
                snapshot.rows[index.ids.at(i)] = index.values.mid(i * index.dimension, index.dimension);
        QStringList missing, ids;
        for (int i = 0; i < documents.size(); ++i) {
            const auto &id = next.ids.at(i);
            if (snapshot.rows.contains(id)) continue;
            missing << documents.at(i);
            ids << id;
        }
        constexpr int batch = 8;
        const int calls = (missing.size() + batch - 1) / batch;
        if (calls) {
            const auto prompt = QObject::tr("Index %1 references at %2?").arg(missing.size()).arg(binding()) + " " +
                QObject::tr("Up to %1 requests. Charges may apply.").arg(calls) + " [y/N]";
            const auto remaining = deadline.remainingTime();
            if (!confirm || !confirm(prompt) || requested != generation) return Error::Consent;
            deadline.setRemainingTime(remaining);
        }
        next.dimension = snapshot.rows.isEmpty() ? 0 : snapshot.rows.first().size();
        for (int i = 0; i < missing.size(); i += batch) {
            if (progress) progress(QString("Index %1/%2").arg(i / batch + 1).arg(calls));
            Response response;
            const auto inputs = missing.mid(i, batch);
            auto error = embed(inputs, response, true);
            if (error != Error::None) return error;
            if (next.dimension && response.dimension != next.dimension) {
                if (store && !rebuild && i == 0) return search(question, true, confirm, wait, selection, deadline);
                return Error::Invalid;
            }
            next.dimension = response.dimension;
            for (int j = 0; j < inputs.size(); ++j)
                snapshot.rows.insert(ids.at(i + j), response.vectors.mid(j * next.dimension, next.dimension));
        }
        for (const auto &id : std::as_const(next.ids)) next.values.append(snapshot.rows.value(id));
        next.rebuilt = calls ? QDateTime::currentDateTimeUtc().toString(Qt::ISODate) : snapshot.rebuilt;
        if (store && (calls || snapshot.dirty)) store = Cache::save(key, hashes, next);
        if (store) next.cache = "sqlite";
        else if (persistent) next.warning = "sqlite unavailable";
        if (!next.warning.isEmpty() && progress) progress(next.warning);
        index = std::move(next);
    }
    if (question.isEmpty()) return Error::None;
    QElapsedTimer timer;
    timer.start();
    Response response;
    if (progress) progress("Embedding");
    auto error = embed({prefixFor(model, true) + question}, response, false);
    if (error != Error::None) return error;
    if (response.dimension != index.dimension) {
        index = {};
        if (persistent) Cache::clear(cacheKey());
        return Error::Invalid;
    }
    const auto elapsed = timer.restart();
    const auto candidates = rank(index, response.vectors);
    const auto micros = timer.nsecsElapsed() / 1000;
    if (observeRanking) observeRanking(candidates);
    const int budget = settings.value("llm_retrieval_budget").toInt();
    const bool hybrid = selection.mode == "hybrid";
    const bool diagnostic = selection.mode.isEmpty();
    selection = choose(candidates, question, hybrid, budget, model);
    if (diagnostic) {
        const auto alternate = choose(candidates, question, true, budget, model);
        selection.details += "\n" + alternate.details + "\nhybrid_selected = " +
            alternate.ids.join(", ") + " " + alternate.reason + "\n" + alternate.hints.join("");
    }
    selection.searchUs = micros;
    selection.details.prepend(QString("embedding_model = %1  cache = %2  embedding_ms = %3  search_us = %4  candidates = %5\n")
        .arg(model, index.cache).arg(elapsed).arg(micros).arg(candidates.size()));
    return Error::None;
}

QString Client::retrieval(const QString &action, const QString &question, const Confirm &confirm, const Wait &wait) {
    if (action == "clear") {
        const auto key = cacheKey();
        const bool persistent = settings.value("llm_retrieval_cache") == "sqlite";
        if (key.isEmpty() || !persistent) {
            const auto prompt = key.isEmpty() ? QObject::tr("Clear all cached catalog vectors? [y/N]")
                                              : QObject::tr("Clear catalog vectors on disk too? [y/N]");
            if (!confirm || !confirm(prompt)) {
                index = {};
                return statusLocal();
            }
        }
        index = {};
        if (!Cache::clear(key)) return "sqlite unavailable";
    } else if (action != "status") {
        if (action == "test" && question.trimmed().isEmpty()) return "/llm retrieval test TEXT";
        Knowledge::Selection selection;
        const auto error = search(question, action == "rebuild", confirm, wait, selection,
                                  QDeadlineTimer(settings.value("llm_timeout").toInt() * 1000));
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
    const auto backend = settings.value("llm_retrieval_backend");
    const auto active = backend == "sqlite-vec" ? QStringLiteral("unavailable") : QStringLiteral("cpp");
    return QString("llm_embedding_model = %1\nrevision = %2\ncache = %9 (%10)\nbackend = %11 (%12)\n"
                   "status = %3\nentries = %4/%5\ndimensions = %6\nbytes = %7\nrebuilt = %8")
        .arg(settings.value("llm_embedding_model"), index.revision,
             !canEmbed() ? "disabled" : index.ids.isEmpty() ? "not initialized" : "ready")
        .arg(index.ids.size()).arg(Knowledge::library().size()).arg(index.dimension)
        .arg(index.values.size() * sizeof(float)).arg(index.rebuilt)
        .arg(index.cache, settings.value("llm_retrieval_cache"), active, backend) +
        "\npending = " + QString::number(Knowledge::library().size() - index.ids.size()) + "\n" + index.warning;
}
}

namespace Terminal::Llm {
Knowledge::Selection choose(const QList<Candidate> &ranked, const QString &question, bool hybrid,
                            int budget, const QString &model, QList<Candidate> *ordered) {
    Knowledge::Selection result;
    result.mode = hybrid ? "hybrid" : "semantic";
    const auto text = Knowledge::normalize(question);
    const auto matches = [&](const QString &phrase) { return text.contains(" " + phrase + " "); };
    QMap<QString, const Knowledge::Entry *> entries;
    for (const auto &e : Knowledge::library()) if (e.supported) entries.insert(e.id, &e);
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
    const double minimum = nomic && hybrid ? .55 : .65;
    const double margin = nomic ? (hybrid ? .04 : .025) : .03;
    result.details = QString("%1  minimum = %2  margin = %3").arg(result.mode).arg(minimum).arg(margin);
    for (const auto &c : candidates.mid(0, 4))
        result.details += QString("\n%1  %2  keyword +%3").arg(c.id).arg(c.score, 0, 'f', 5).arg(c.bonus);
    if (!excluded.isEmpty()) result.details += "\nexcluded = " + excluded.join(", ");
    if (candidates.isEmpty() || candidates.first().score < minimum) result.reason = "low similarity";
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
