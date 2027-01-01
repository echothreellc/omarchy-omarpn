#include "shellcompletion.h"
#include "clisessions.h"
#include "clihelp.h"
#include "decimal.h"
#include "terminalinput.h"
#include <algorithm>
#include <QByteArray>
#include <QStringList>
#include <cstdio>
#include <unistd.h>

namespace Terminal {
namespace {
struct Request {
    ShellClient client;
    QStringList before, after;
    QString prefix, suffix;
};

struct Candidate {
    QString kind, word, description;
};

enum Mode { Interactive = 1, Expression = 2, Script = 4, Listing = 8, Exclusive = 16 };
struct Option {
    const char *name;
    int modes;
    QString description;
};

bool matches(const Request &r, const QString &word) {
    return word.startsWith(r.prefix, Qt::CaseInsensitive)
        && word.endsWith(r.suffix, Qt::CaseInsensitive);
}

// Rank the editable token, preserving earlier operands in a quoted expression.
QList<Candidate> vocabulary(const Request &r, bool topic, bool literalOnly = false) {
    // The leading text is repeated in every candidate for a quoted expression.
    if (r.prefix.size() > 4096) return {};
    const auto start = topic ? 0 : r.prefix.lastIndexOf(' ') + 1;
    const auto lead = r.prefix.left(start);
    const auto prefix = r.prefix.mid(start);
    if (literalOnly && start) return {};
    QStringList words;
    QString unit;
    const auto split = prefix.indexOf('_');
    if (!topic && split > 0) {
        if (Decimal::parse(prefix.left(split)).error != Decimal::Error::None) return {};
        unit = prefix.left(split + 1);
        words = Decimal::unitSymbols();
    } else {
        if (literalOnly || prefix.startsWith("--")) return {};
        const Backend empty;
        words = complete(empty, topic ? "/help " : "0 ", false).candidates;
    }

    const auto filter = prefix.mid(unit.size());
    QList<Candidate> groups[8];
    for (const auto &word : words) {
        if (!word.endsWith(r.suffix, Qt::CaseInsensitive)) continue;
        const auto help = unit.isEmpty() ? commandHelp(word) : CommandHelp{};
        if (topic && help.usage.isEmpty() && word != "/session") continue;
        const auto summary = help.note.isEmpty() ? help.usage : help.note.section(". ", 0, 0);
        const auto pos = word.indexOf(filter, 0, Qt::CaseInsensitive);
        int rank;
        if (pos == 0) rank = filter.size() == word.size() ? 0 : 2;
        else if (pos > 0) rank = 4;
        else if (topic && (help.note.contains(filter, Qt::CaseInsensitive)
                           || help.usage.contains(filter, Qt::CaseInsensitive))) rank = 6;
        else continue;
        if (pos >= 0 && word.mid(pos, filter.size()) != filter) ++rank;
        groups[rank].append({topic ? "topic" : unit.isEmpty() ? "command" : "unit",
                             lead + unit + word, summary});
    }
    QList<Candidate> result;
    for (const auto &group : groups) result += group;
    return result;
}

QList<Candidate> candidates(const Request &r) {
    const bool cli = r.client == ShellClient::Cli;
    const auto previous = r.before.value(r.before.size() - 1);
    const auto first = r.before.value(0);
    const auto end = r.before.indexOf("--");
    if (end >= 0) {
        const auto options = r.before.mid(0, end);
        if (!cli || options.contains("--keys") || options.contains("--list-sessions") ||
            options.contains("--version") || options.contains("-v")) return {};
        if (first == "--import-hp48" || first == "--export-hp48") {
            if (end != 1 || r.before.size() != 2 || !r.after.isEmpty()) return {};
            return {{"path", {}, {}}};
        }
        const auto mode = options.indexOf("--mode");
        if (mode >= 0 && options.value(mode + 1).toLower() != "rpn") return {};
        return vocabulary(r, false, options.contains("-f") || options.contains("--file"));
    }
    // Offer an explicit version query even after a path or expression.
    if (r.prefix.startsWith("--v") && matches(r, "--version"))
        return {{"option", "--version", QObject::tr("Show version")}};
    if (cli && (first == "help" || first == "/help" || first == "--help" || first == "-h"))
        return r.before.size() == 1 && r.after.isEmpty() ? vocabulary(r, true) : QList<Candidate>{};
    if (cli && (first == "--import-hp48" || first == "--export-hp48")) {
        if (r.before.size() != 1 || !r.after.isEmpty()) return {};
        return {{"path", {}, {}}};
    }
    if (cli && first == "--keys") return {};
    if (cli && (previous == "-f" || previous == "--file"))
        return {{"script-path", {}, {}}};

    QList<Candidate> result;
    // Check both sides of the cursor, skipping option operands. A filename
    // can contain spaces or look like an expression.
    static const Option options[] = {
        {"--fresh", Interactive, QObject::tr("Start without a saved session")},
        {"--session", Interactive, QObject::tr("Open a named session")},
        {"--no-config", Interactive | Listing, QObject::tr("Ignore configuration and startup script")},
        {"--no-startup", Interactive, QObject::tr("Skip the startup script")},
        {"--no-color", Interactive, QObject::tr("Disable terminal colors")},
        {"--full", Interactive | Script | Expression, QObject::tr("Show stored precision")},
        {"--mode", Interactive | Expression, "rpn | alg | fun"},
        {"--json", Expression | Script | Listing, QObject::tr("Print a JSON snapshot")},
        {"--list-sessions", Listing, QObject::tr("List saved sessions")},
        {"--file", Script, QObject::tr("Run an RPN script")},
        {"-f", Script, QObject::tr("Run an RPN script")},
        {"--keys", Exclusive, QObject::tr("Read keypad actions")},
        {"--import-hp48", Exclusive, QObject::tr("Import HP 48 source")},
        {"--export-hp48", Exclusive, QObject::tr("Export HP 48 source")},
        {"--version", Exclusive | Interactive, QObject::tr("Show version")},
        {"-v", Exclusive | Interactive, QObject::tr("Show version")},
        {"--help", Exclusive | Interactive, QObject::tr("Show help")},
        {"-h", Exclusive | Interactive, QObject::tr("Show help")}
    };
    const auto marker = r.after.indexOf("--");
    const auto words = r.before + r.after.mid(0, marker);
    int modes = cli ? Interactive | Script | Expression | Listing | Exclusive : Interactive;
    QStringList used;
    bool expression = false, script = false, postfix = true;
    for (qsizetype i = 0; i < words.size(); ++i) {
        const auto &word = words[i];
        if (word == "--version" || word == "-v" || word == "--help" || word == "-h" || word == "--keys" ||
            word == "--import-hp48" || word == "--export-hp48") return {};
        if (word == "--mode" && i + 1 != r.before.size()) {
            const auto name = words.value(++i).toLower();
            if (!entryModes.contains(name)) return {};
            postfix = name == "rpn";
        } else if (word == "-f" || word == "--file" || word == "--session") {
            // The active operand is absent from words. Keep the following flag.
            if (i + 1 != r.before.size()) ++i;
        }
        const auto opt = std::find_if(std::begin(options), std::end(options),
                                      [&](const Option &o) { return word == o.name; });
        if (opt == std::end(options)) {
            if (script) continue;
            if (word.startsWith("--")) return {};
            expression = true;
            modes &= Expression;
            continue;
        }
        modes &= opt->modes;
        used.append(word);
        if (word == "-f" || word == "--file") script = true;
    }
    if (!modes) return {};
    if (previous == "--mode") {
        for (const auto &name : entryModes.keys())
            if (matches(r, name)) result.append({"mode", name, modeDescription(name)});
        return result;
    }
    if (previous == "--session") {
        if (!(modes & Interactive) || used.contains("--fresh")) return {};
        for (const auto &name : CliSessions::names())
            if (matches(r, name)) result.append({"session", name, {}});
        return result;
    }
    const bool fileArgs = r.before.contains("-f") || r.before.contains("--file");
    if (fileArgs && !r.prefix.startsWith("--")) return vocabulary(r, false, true);
    if (!expression) {
        for (const auto &option : options) {
            const QString name = option.name;
            if (!(modes & option.modes) || used.contains(name) || !matches(r, name)) continue;
            if ((option.modes & Exclusive) && !words.isEmpty()) continue;
            if (script && (name == "-f" || name == "--file")) continue;
            if ((name == "--fresh" && used.contains("--session")) ||
                (name == "--session" && used.contains("--fresh")) ||
                (name == "--no-startup" && used.contains("--no-config")) ||
                (name == "--no-config" && used.contains("--no-startup")) ||
                (name == "--full" && used.contains("--json")) ||
                (name == "--json" && used.contains("--full"))) continue;
            result.append({"option", name, option.description});
        }
    }
    if ((modes & Expression) && postfix && !script && !r.prefix.startsWith("--"))
        result += vocabulary(r, false);
    return result;
}
}

int shellCompletion(ShellClient client, int argc, char **argv) {
    // Read the original argv before Qt can consume application switches.
    if (argc != 3 || QByteArray(argv[1]) != "--complete-v1" || isatty(STDIN_FILENO)) return 2;
    bool ok;
    const auto index = QByteArray(argv[2]).toInt(&ok);
    if (!ok || index < 0 || index > 1022 || QByteArray::number(index) != argv[2]) return 2;

    constexpr int limit = 65536;
    QByteArray input(limit + 1, Qt::Uninitialized);
    input.resize(std::fread(input.data(), 1, limit + 1, stdin));
    if (std::ferror(stdin) || input.size() > limit || !input.endsWith('\0') || !input.isValidUtf8())
        return 2;
    input.chop(1);
    const auto fields = QString::fromUtf8(input).split(QChar::Null);
    if (fields.size() > 1024 || fields.size() < index + 2) return 2;
    const Request request{client, fields.mid(0, index), fields.mid(index + 2),
                          fields[index], fields[index + 1]};
    QByteArray output;
    for (const auto &item : candidates(request)) {
        auto printable = [](const QString &text) {
            for (const auto c : text)
                if (c.category() == QChar::Other_Control) return false;
            return true;
        };
        const auto summary = item.description.simplified().left(160);
        if (!printable(item.word) || !printable(summary)) continue;
        const auto line = (item.kind + '\t' + item.word + '\t' + summary + '\n').toUtf8();
        if (output.size() + line.size() > limit) break;
        output += line;
    }
    return std::fwrite(output.constData(), 1, output.size(), stdout) == size_t(output.size()) ? 0 : 2;
}
}
