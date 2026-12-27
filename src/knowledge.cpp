#include "knowledge.h"
#include "terminal.h"
#include <QFile>
#include <QJsonDocument>
#include <algorithm>

static void loadKnowledge() {
    Q_INIT_RESOURCE(knowledge);
}

namespace Terminal::Knowledge {
static QStringList strings(const QJsonValue &value) {
    QStringList items;
    for (const auto &item : value.toArray()) items << item.toString();
    return items;
}

const QList<Entry> &library() {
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
            const auto native = obj.value("native").toObject();
            const auto ops = strings(obj.value("operations"));
            const bool supported = !ops.isEmpty() && std::all_of(ops.begin(), ops.end(),
                [&](const auto &token) { return allowed.contains(token); });
            result.append({obj.value("id").toString(), obj.value("reference").toString(),
                example.value("question").toString(), strings(example.value("tokens")).join(' '),
                example.value("expected").toString(), strings(obj.value("synonyms")),
                strings(obj.value("exclude")), supported, native.value("category").toString(),
                native.value("rpn").toString(), native.value("target").toString()});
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

QString normalize(QString text) {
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

// Only trusted catalog text enters the system instructions. The question is
// used locally for ranking and never interpolated into the definitions.
FunctionSet discover(QString question, const QMap<QString, double> &scores, FunctionMode mode,
                     const QString &angle, int budget) {
    FunctionSet result;
    if (mode == FunctionMode::Base) return result;
    struct Match { const Restricted::Operation *op; int priority; double similarity; };
    QList<Match> matches;
    const auto text = normalize(question.replace("π", " pi ").replace("^", " power "));
    const auto contains = [&](const QString &phrase) {
        return text.contains(normalize(phrase));
    };
    const bool flat = !scores.isEmpty() && std::all_of(scores.begin(), scores.end(),
        [&](double score) { return score == scores.first(); });
    for (const auto &op : Restricted::functions()) {
        int priority = 0;
        const auto score = scores.value(op.id, 0);
        if (mode == FunctionMode::Full) priority = 1;
        else {
            if (mode == FunctionMode::Dynamic && !flat && score >= .65) priority = 1;
            if (std::any_of(op.aliases.begin(), op.aliases.end(), contains)) priority = 2;
            if (op.token != "ten" && contains(op.token)) priority = 3;
            if (op.token == "fact" && question.contains(QRegularExpression(R"(\d!)"))) priority = 3;
            if (op.token == "square" && contains("square root") && !contains("squared")) priority = 0;
            if (op.token == "root" && contains("square root") && !contains("cube root")) priority = 0;
        }
        if (priority && (!op.angular || !angle.isEmpty())) matches.append({&op, priority, score});
    }
    std::sort(matches.begin(), matches.end(), [](const auto &a, const auto &b) {
        if (a.priority != b.priority) return a.priority > b.priority;
        if (a.similarity != b.similarity) return a.similarity > b.similarity;
        return a.op->id < b.op->id;
    });
    for (const auto &match : matches) {
        const auto &op = *match.op;
        const auto unit = op.angular ? " (" + angle + ")" : QString();
        const auto line = op.inputs() + op.token + "  " + op.description + unit +
            (op.keepsY ? ", keeps y (use / and * for percentage alone)" : "") + "\n";
        if (mode != FunctionMode::Full &&
            (result.tokens.size() >= 6 || result.estimate + line.toUtf8().size() > budget)) continue;
        result.tokens << op.token;
        result.lines << line;
        result.scores << op.token + "=" + QString::number(match.similarity, 'f', 3);
        result.estimate += line.toUtf8().size();
    }
    return result;
}

QString percentageExamples() {
    return "Percentage increase from 48 to 66: 66 48 - 48 / 100 *\n"
           "Discount rate (positive) when price falls from 75 to 63: 75 63 - 75 / 100 *\n"
           "Original price if you paid 68 after 15% off: 68 1 15 100 / - /\n"
           "39 is 65% of what number? 39 100 * 65 /\n";
}

QString Selection::percentageGuide(const QString &category, bool expanded) const {
    if (!functions.tokens.contains("%")) return {};
    const bool relevant = category == "currency" || category == "percentage_ratio" ||
        (!ids.isEmpty() && std::any_of(library().cbegin(), library().cend(), [&](const Entry &entry) {
            return (entry.category == "percent" || entry.id.startsWith("percent.")) && ids.contains(entry.id);
        }));
    if (!relevant) return {};
    QString guide = "Choose by the requested result. Use the user's numbers.\n"
           "15% of 320 (tax, tip or savings alone): 320 15 * 100 /\n"
           "Total including 15% tax or tip: 320 15 % +\n"
           "Price after 15% off: 320 15 % -\n"
           "% keeps the original amount. Never use % for the percentage amount alone.\n";
    if (expanded) guide += percentageExamples();
    return guide;
}

// Apply the same prompt contract to keyword and vector matches. Keep the
// original scalar example when the percent operation is unavailable.
void Selection::adaptExamples(const QString &physicalCategory, int budget) {
    for (int i = 0; i < ids.size();) {
        const auto &entries = library();
        const auto entry = std::find_if(entries.begin(), entries.end(),
            [&](const Entry &candidate) { return candidate.id == ids.at(i); });
        const bool physical = !physicalCategory.isEmpty();
        const bool usable = entry != entries.end() && (physical
            ? entry->category == physicalCategory
            : entry->category == "percent" && functions.tokens.contains("%"));
        if (!usable && !physical) {
            ++i;
            continue;
        }
        estimate -= hints.at(i).toUtf8().size();
        if (usable) {
            QJsonObject reply{{"rpn",entry->rpn}};
            if (physical) reply.insert("target",entry->target);
            const auto hint = entry->title + "\nExample: " + entry->question + "\n" +
                QString::fromUtf8(QJsonDocument(reply).toJson(QJsonDocument::Compact)) +
                "\nUse the values in the user's question.\n";
            const int cost = hint.toUtf8().size();
            if (estimate + cost <= budget) {
                hints[i++] = hint;
                estimate += cost;
                continue;
            }
        }
        ids.removeAt(i);
        hints.removeAt(i);
        reason = usable ? "reference budget" : "different unit category";
    }
}

void Selection::dropLast() {
    estimate -= hints.takeLast().toUtf8().size();
    ids.removeLast();
    reason = "context limit";
}

Selection select(const QString &question, const Config &config) {
    Selection result;
    result.mode = config.value("llm_retrieval_mode") == "keywords" ? "keywords" : "off";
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
        const auto hint = entry.hint();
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
