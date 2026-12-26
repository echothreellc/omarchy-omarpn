#include "knowledge.h"
#include "terminal.h"
#include <QFile>
#include <algorithm>

static void loadKnowledge() {
    Q_INIT_RESOURCE(knowledge);
}

namespace Terminal::Knowledge {
struct Entry {
    QString id, title, question, expression, expected;
    QStringList phrases, excluded;
    bool supported;
};

static QStringList strings(const QJsonValue &value) {
    QStringList items;
    for (const auto &item : value.toArray()) items << item.toString();
    return items;
}

static const QList<Entry> &library() {
    static const auto entries = [] {
        loadKnowledge();
        QFile file(":/knowledge.json");
        QList<Entry> result;
        if (!file.open(QIODevice::ReadOnly)) return result;
        const auto root = Llm::strictObject(file.readAll());
        if (root.value("version") != revision) return result;
        QStringList allowed;
        for (const auto &op : Restricted::catalog(Restricted::Profile::Story)) allowed << op.token;
        for (const auto &value : root.value("entries").toArray()) {
            const auto obj = value.toObject();
            const auto example = obj.value("example").toObject();
            const auto ops = strings(obj.value("operations"));
            const bool supported = !ops.isEmpty() && std::all_of(ops.begin(), ops.end(),
                [&](const auto &token) { return allowed.contains(token); });
            result.append({obj.value("id").toString(), obj.value("reference").toString(),
                example.value("question").toString(), strings(example.value("tokens")).join(' '),
                example.value("expected").toString(), strings(obj.value("synonyms")),
                strings(obj.value("exclude")), supported});
        }
        return result;
    }();
    return entries;
}

QStringList topics() {
    QStringList ids;
    for (const auto &entry : library()) ids << entry.id;
    return ids;
}

static QString normalize(QString text) {
    static const QRegularExpression separators("[^a-z0-9]+");
    return " " + text.toLower().replace('%', " percent ").replace(separators, " ").trimmed() + " ";
}

CommandHelp help(const QString &topic) {
    const auto query = normalize(topic);
    for (const auto &entry : library()) {
        if (topic.compare(entry.id, Qt::CaseInsensitive) == 0 ||
            entry.phrases.contains(query.trimmed()) || normalize(entry.title) == query)
            return {entry.id + " — " + entry.title, entry.expression + " → " + entry.expected, entry.question};
    }
    return {};
}

void Selection::dropLast() {
    estimate -= hints.takeLast().toUtf8().size();
    ids.removeLast();
    reason = "context limit";
}

Selection select(const QString &question, const Config &config) {
    Selection result;
    result.mode = config.value("llm_retrieval_keywords") == "on" ? "keyword" : "off";
    if (result.mode == "off") return result;
    const auto text = normalize(question);
    struct Match { const Entry *entry; int score; };
    QList<Match> ranked;
    const auto matches = [&](const QString &phrase) { return text.contains(" " + phrase + " "); };
    for (const auto &entry : library()) {
        if (!entry.supported || std::any_of(entry.excluded.begin(), entry.excluded.end(), matches)) continue;
        int score = 0;
        for (const auto &phrase : entry.phrases)
            if (matches(phrase)) score = qMax(score, int(phrase.count(' ')) + 1);
        if (score >= 2) ranked.append({&entry, score});
    }
    std::sort(ranked.begin(), ranked.end(), [](const Match &a, const Match &b) {
        return a.score != b.score ? a.score > b.score : a.entry->id < b.entry->id;
    });
    if (ranked.isEmpty()) {
        result.reason = "no strong match";
        return result;
    }
    if (ranked.size() > 1 && ranked[0].score == ranked[1].score) {
        result.reason = "ambiguous";
        return result;
    }
    const int limit = config.value("llm_retrieval_count").toInt();
    const int budget = config.value("llm_retrieval_budget").toInt();
    QSet<QString> topics;
    for (const auto &match : ranked) {
        const auto &entry = *match.entry;
        const auto topic = entry.id.section('.', 0, 0);
        if (topics.contains(topic)) continue;
        const auto hint = entry.title + "\nExample: " + entry.question +
            "\nRPN: " + entry.expression + "\nUse the values in the user's question.\n";
        // Same conservative upper estimate as the transport, one token per byte.
        const int cost = hint.toUtf8().size();
        if (result.estimate + cost > budget) {
            result.reason = "reference budget";
            continue;
        }
        result.ids << entry.id;
        result.hints << hint;
        result.estimate += cost;
        topics.insert(topic);
        if (result.ids.size() >= limit || topic == "multi") break;
    }
    return result;
}
}
