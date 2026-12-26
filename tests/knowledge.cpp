#include "knowledge.h"
#include "llm.h"
#include "restricted.h"
#include <QCoreApplication>
#include <QFile>
#include <QSet>
#include <QDebug>

static bool line(const QString &text) {
    return !text.trimmed().isEmpty() && text.size() <= 256 &&
        std::all_of(text.begin(), text.end(), [](QChar c) { return c.isPrint(); });
}

static void verify(const QJsonObject &entry, QSet<QString> &ids) {
    const auto id = entry.value("id").toString();
    const auto example = entry.value("example").toObject();
    const auto tokens = example.value("tokens").toArray().toVariantList();
    static const QRegularExpression pattern(R"(^[a-z]+\.[a-z]+$)");
    if (entry.size() != 9 || !pattern.match(id).hasMatch() || ids.contains(id) ||
        entry.value("version").toInt() < 1 || entry.value("kind") != "worked-example" ||
        entry.value("topic") != id.section('.', 0, 0) || !line(entry.value("reference").toString()) ||
        example.size() != 3 || !line(example.value("question").toString()) ||
        entry.value("synonyms").toArray().isEmpty()) qFatal("Invalid entry %s", qPrintable(id));
    ids.insert(id);
    for (const auto key : {"synonyms", "exclude", "operations"}) {
        const auto list = entry.value(key);
        QSet<QString> seen;
        if (!list.isArray()) qFatal("Missing %s for %s", key, qPrintable(id));
        for (const auto &item : list.toArray()) {
            if (!line(item.toString()) || seen.contains(item.toString()))
                qFatal("Invalid %s for %s", key, qPrintable(id));
            seen.insert(item.toString());
        }
    }
    QStringList program, operations;
    for (const auto &token : tokens) {
        if (token.typeId() != QMetaType::QString) qFatal("Invalid token for %s", qPrintable(id));
        program << token.toString();
    }
    constexpr auto profile = Restricted::Profile::Story;
    for (const auto &op : Restricted::catalog(profile))
        if (program.contains(op.token)) operations << op.token;
    operations.sort();
    if (QJsonArray::fromStringList(operations) != entry.value("operations"))
        qFatal("Stale operation list for %s", qPrintable(id));
    const auto result = Restricted::Calculation::evaluate(profile, program);
    if (result.error() != Restricted::Error::None || result.fullText() != example.value("expected"))
        qFatal("Incorrect example %s returned %s", qPrintable(id), qPrintable(result.fullText()));
}

int main(int argc, char **argv) {
    QCoreApplication app(argc, argv);
    QSet<QString> idsSeen, names;
    for (const auto &op : Restricted::catalog(Restricted::Profile::Story) + Restricted::functions()) {
        if (idsSeen.contains(op.id) || names.contains(op.token) || !line(op.description) ||
            op.aliases.isEmpty() || op.example.last() != op.token || op.example.size() != op.operands.size() + 1)
            qFatal("Invalid function metadata");
        idsSeen.insert(op.id);
        names.insert(op.token);
        Backend engine;
        for (int i = 0; i < op.example.size(); ++i) {
            const auto step = engine.instruction(op.example, i);
            engine.press(step.action, step.payload);
            if (!engine.error().isEmpty()) qFatal("Invalid example %s", qPrintable(op.id));
        }
        QStringList expected{op.expected};
        if (op.keepsY) expected.prepend(op.example.first());
        if (engine.rows() != expected)
            qFatal("Unexpected %s example: %s", qPrintable(op.id), qPrintable(engine.rows().join(" ")));
    }
    QFile file(app.arguments().at(1));
    if (!file.open(QIODevice::ReadOnly)) return 1;
    const auto library = Terminal::Llm::strictObject(file.readAll());
    const auto entries = library.value("entries").toArray();
    if (library.size() != 2 || library.value("version") != Terminal::Knowledge::revision || entries.size() < 75) return 1;
    QSet<QString> ids;
    for (const auto &entry : entries) verify(entry.toObject(), ids);
}
