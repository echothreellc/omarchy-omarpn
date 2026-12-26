#include "terminal.h"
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

Error Client::search(const QString &question, bool rebuild, const Confirm &confirm, const Wait &wait,
                     Knowledge::Selection &selection, QDeadlineTimer deadline) {
    if (!canEmbed()) return Error::Disabled;
    if (busy() || !wait) return Error::Busy;
    if (question.toUtf8().size() > 8192) return Error::Budget;
    const auto requested = generation;
    const auto model = settings.value("llm_embedding_model");
    const auto revision = evidence.value(Role::Embedding).revision;
    if (!question.isEmpty() && !authorize(confirm, true)) return Error::Consent;
    auto embed = [&](const QStringList &inputs, Response &response) {
        if (requested != generation) return Error::Cancelled;
        if (deadline.hasExpired()) return Error::Timeout;
        if (reserveEmbedding && !reserveEmbedding()) return Error::Budget;
        Request request;
        request.role = Role::Embedding;
        request.operation = Operation::Embed;
        request.batch = inputs;
        request.deadline = deadline;
        // The batch or private query was approved before entering this loop.
        auto error = send(request, {}, [&](Response r) { response = std::move(r); }, true);
        if (error != Error::None) return error;
        wait(*this);
        if (busy()) cancel();
        QCoreApplication::sendPostedEvents(nullptr, QEvent::DeferredDelete);
        return requested == generation ? response.error : Error::Cancelled;
    };
    if (rebuild || index.ids.isEmpty() || index.revision != revision) {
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
        constexpr int batch = 8;
        const int calls = (documents.size() + batch - 1) / batch;
        const auto prompt = QObject::tr("Index %1 references at %2?").arg(documents.size()).arg(binding()) + " " +
            QObject::tr("Up to %1 requests. Charges may apply.").arg(calls) + " [y/N]";
        if (!confirm || !confirm(prompt) || requested != generation) return Error::Consent;
        for (int i = 0; i < documents.size(); i += batch) {
            if (progress) progress(QString("Index %1/%2").arg(i / batch + 1).arg(calls));
            Response response;
            auto error = embed(documents.mid(i, batch), response);
            if (error != Error::None) return error;
            if (next.dimension && response.dimension != next.dimension) return Error::Invalid;
            next.dimension = response.dimension;
            next.values.append(response.vectors);
        }
        next.rebuilt = QDateTime::currentDateTimeUtc().toString(Qt::ISODate);
        index = std::move(next);
    }
    if (question.isEmpty()) return Error::None;
    QElapsedTimer timer;
    timer.start();
    Response response;
    if (progress) progress("Embedding");
    auto error = embed({prefixFor(model, true) + question}, response);
    if (error != Error::None) return error;
    if (response.dimension != index.dimension) {
        index = {};
        return Error::Invalid;
    }
    const auto elapsed = timer.restart();
    const auto candidates = rank(index, response.vectors);
    selection.mode = "semantic";
    selection.details = QString("embedding_model = %1  embedding_ms = %2  search_us = %3  candidates = %4")
        .arg(model).arg(elapsed).arg(timer.nsecsElapsed() / 1000).arg(candidates.size());
    for (const auto &candidate : candidates.mid(0, 4))
        selection.details += QString("\n%1  %2").arg(candidate.id).arg(candidate.score, 0, 'f', 5);
    if (candidates.isEmpty() || candidates.first().score < 0.5 ||
        (candidates.size() > 1 && candidates.first().score - candidates.at(1).score < 0.01)) {
        selection.reason = "ambiguous";
        return Error::None;
    }
    for (const auto &e : Knowledge::library()) {
        if (e.id != candidates.first().id) continue;
        const int size = e.hint().toUtf8().size();
        if (size > settings.value("llm_retrieval_budget").toInt()) selection.reason = "reference budget";
        else {
            selection.ids << e.id;
            selection.hints << e.hint();
            selection.estimate = size;
        }
    }
    return Error::None;
}

QString Client::retrieval(const QString &action, const QString &question, const Confirm &confirm, const Wait &wait) {
    if (action == "clear") index = {};
    else if (action != "status") {
        if (action == "test" && question.trimmed().isEmpty()) return "/llm retrieval test TEXT";
        Knowledge::Selection selection;
        const auto error = search(question, action == "rebuild", confirm, wait, selection,
                                  QDeadlineTimer(settings.value("llm_timeout").toInt() * 1000));
        if (error != Error::None) return "llm_embedding_model: " + failure(error);
        if (!question.isEmpty())
            return selection.details + "\nselected = " + selection.ids.join(", ") +
                QString("\nreference_tokens_estimate = %1  %2\n").arg(selection.estimate).arg(selection.reason) +
                selection.hints.join("");
    }
    return QString("llm_embedding_model = %1\nrevision = %2\ncache = memory\nbackend = cpp\n"
                   "status = %3\nentries = %4/%5\ndimensions = %6\nbytes = %7\nrebuilt = %8")
        .arg(settings.value("llm_embedding_model"), index.revision,
             !canEmbed() ? "disabled" : index.ids.isEmpty() ? "not initialized" : "ready")
        .arg(index.ids.size()).arg(Knowledge::library().size()).arg(index.dimension)
        .arg(index.values.size() * sizeof(float)).arg(index.rebuilt);
}
}
