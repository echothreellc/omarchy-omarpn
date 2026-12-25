#include "shellcompletion.h"
#include "clisessions.h"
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
    const char *description;
};
const Option options[] = {
    {"--fresh", Interactive, "Start without a saved session"},
    {"--session", Interactive, "Open a named session"},
    {"--no-config", Interactive | Listing, "Ignore configuration and startup script"},
    {"--no-startup", Interactive, "Skip the startup script"},
    {"--no-color", Interactive, "Disable terminal colors"},
    {"--full", Interactive | Script | Expression, "Show stored precision"},
    {"--json", Expression | Script | Listing, "Print a JSON snapshot"},
    {"--list-sessions", Listing, "List saved sessions"},
    {"--file", Script, "Run an RPN script"},
    {"-f", Script, "Run an RPN script"},
    {"--keys", Exclusive, "Read keypad actions"},
    {"--import-hp48", Exclusive, "Import HP 48 source"},
    {"--export-hp48", Exclusive, "Export HP 48 source"},
    {"--help", Exclusive | Interactive, "Show help"},
    {"-h", Exclusive | Interactive, "Show help"}
};

bool matches(const Request &r, const QString &word) {
    return word.startsWith(r.prefix, Qt::CaseInsensitive)
        && word.endsWith(r.suffix, Qt::CaseInsensitive);
}

QList<Candidate> candidates(const Request &r) {
    const bool cli = r.client == ShellClient::Cli;
    const auto previous = r.before.value(r.before.size() - 1);
    const auto first = r.before.value(0);
    if (cli && (first == "--import-hp48" || first == "--export-hp48"))
        return r.before.size() == 1 ? QList<Candidate>{{"path", {}, {}}} : QList<Candidate>{};
    if (cli && first == "--keys") return {};
    if (cli && (previous == "-f" || previous == "--file"))
        return {{"script-path", {}, {}}};

    QList<Candidate> result;
    if (previous == "--session") {
        if (r.before.contains("--fresh") || r.after.contains("--fresh")) return {};
        for (const auto &name : CliSessions::names())
            if (matches(r, name)) result.append({"session", name, {}});
        return result;
    }

    // Check both sides of the cursor, skipping option operands. A filename
    // can contain spaces or look like an expression.
    const auto words = r.before + r.after;
    int modes = cli ? Interactive | Script | Expression | Listing | Exclusive : Interactive;
    QStringList used;
    bool expression = false, script = false;
    for (qsizetype i = 0; i < words.size(); ++i) {
        const auto &word = words[i];
        if (word == "--help" || word == "-h" || word == "--keys" ||
            word == "--import-hp48" || word == "--export-hp48") return {};
        if (word == "-f" || word == "--file" || word == "--session") ++i;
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
    if (!modes || expression) return {};
    const bool fileArgs = r.before.contains("-f") || r.before.contains("--file");
    if (fileArgs && !r.prefix.startsWith("--")) return {};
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
        result.append({"option", name, QObject::tr(option.description)});
    }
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
