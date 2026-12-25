#include "backend.h"
#include "clihelp.h"
#include "decimal.h"
#include <QCoreApplication>
#include <QDir>
#include <QFile>
#include <QFileInfo>
#include <QJsonDocument>
#include <QLockFile>
#include <QSaveFile>
#include <QRegularExpression>
#include <QTextStream>

#include <cstdlib>
#include <cstring>
#include <editline/readline.h>
#include <unistd.h>

namespace {

QString stateDirectory() {
    QString root = qEnvironmentVariable("XDG_STATE_HOME");
    if (!QDir::isAbsolutePath(root)) root = QDir::homePath() + "/.local/state";
    return root + "/omarpn-cli";
}

bool validSessionName(const QString &name) {
    static const QRegularExpression pattern(R"(\A[A-Za-z0-9][A-Za-z0-9_-]{0,63}\z)");
    return pattern.match(name).hasMatch();
}

QString configDirectory() {
    QString root = qEnvironmentVariable("XDG_CONFIG_HOME");
    if (!QDir::isAbsolutePath(root)) root = QDir::homePath() + "/.config";
    return root + "/omarpn-cli";
}

struct Config {
    Backend::SessionDefaults defaults;
    QString session;
    QString color = "auto";
    int stackDepth = 100;
    int precision = 10;
    int historySize = 100;

    bool assign(const QString &key, const QString &value) {
        bool ok;
        const int n = value.toInt(&ok);
        const auto within = [&](int max) { return ok && n >= 1 && n <= max; };
        if (key == "stack_depth" && within(100)) stackDepth = n;
        else if (key == "precision" && within(20)) precision = n;
        else if (key == "history_size" && within(10000)) historySize = n;
        else if (key == "undo_size" && within(255)) defaults.undoLimit = n;
        else if (key == "results_size" && within(255)) defaults.resultLimit = n;
        else if (key == "word_size" && within(64)) defaults.wordSize = n;
        else if (key == "angle" && (value == "deg" || value == "rad")) defaults.degrees = value == "deg";
        else if (key == "base") {
            static const QMap<QString, int> bases{{"bin", 2}, {"oct", 8}, {"dec", 10}, {"hex", 16}};
            if (!bases.contains(value)) return false;
            defaults.base = bases.value(value);
        } else if (key == "color" && (value == "auto" || value == "never" || value == "always")) color = value;
        else if (key == "default_session" && validSessionName(value)) session = value;
        else return false;
        return true;
    }

    void load(QTextStream &errors) {
        QFile file(configDirectory() + "/config");
        if (!file.exists()) return;
        if (!file.open(QIODevice::ReadOnly | QIODevice::Text)) {
            errors << file.fileName() << ": " << file.errorString() << Qt::endl;
            return;
        }
        QTextStream input(&file);
        QString line;
        int number = 0;
        while (input.readLineInto(&line)) {
            ++number;
            line = line.section('#', 0, 0).trimmed();
            if (line.isEmpty()) continue;
            const auto split = line.indexOf('=');
            if (split <= 0 || !assign(line.left(split).trimmed(), line.mid(split + 1).trimmed()))
                errors << file.fileName() << ':' << number << ": "
                       << QObject::tr("Invalid setting") << ": " << line << Qt::endl;
        }
    }
};

struct History {
    explicit History(int limit) : limit(limit) {}
    int limit;
    quint64 first = 1;
    QList<QByteArray> lines;

    QByteArray lookup(const QByteArray &query) const {
        if (query == "!") return lines.value(lines.size() - 1);
        if (query.isEmpty()) return {};
        if (query.front() == '-' || (query.front() >= '0' && query.front() <= '9')) {
            const bool relative = query.front() == '-';
            bool ok;
            const auto n = query.mid(relative ? 1 : 0).toULongLong(&ok);
            const auto size = quint64(lines.size());
            if (!ok || !n) return {};
            if (relative) return n <= size ? lines.at(size - n) : QByteArray();
            return n >= first && n - first < size ? lines.at(n - first) : QByteArray();
        }
        const bool contains = query.startsWith('?');
        if (contains && (query.size() < 3 || !query.endsWith('?'))) return {};
        const auto text = contains ? query.sliced(1, query.size() - 2) : query;
        for (auto it = lines.crbegin(); it != lines.crend(); ++it) {
            if (contains ? it->contains(text) : it->startsWith(text)) return *it;
        }
        return {};
    }

    void append(const QByteArray &command) {
        lines.append(command);
        if (lines.size() > limit) {
            lines.removeFirst();
            ++first;
        }
    }
};

History recentCommands(const QString &path, int limit) {
    QFile file(path);
    History history(limit);
    if (file.open(QIODevice::ReadOnly)) {
        while (!file.atEnd()) {
            const auto line = file.readLine().trimmed();
            // Ignore the numbering header written by the previous CLI.
            if (history.lines.isEmpty() && line.startsWith("#omarpn-history ") &&
                line.mid(16).toULongLong()) continue;
            if (!line.isEmpty()) history.append(line);
        }
    }
    history.first = 1;
    return history;
}

void savePrivate(const QString &path, const QByteArray &data) {
    QSaveFile file(path);
    if (!file.open(QIODevice::WriteOnly) ||
        !file.setPermissions(QFileDevice::ReadOwner | QFileDevice::WriteOwner) ||
        file.write(data) != data.size() || !file.commit())
        qWarning().noquote() << path << file.errorString();
}

void remember(const QString &path, History &commands, const QByteArray &command) {
    if (!commands.lines.isEmpty() && commands.lines.last() == command) return;
    commands.append(command);
    add_history(command.constData());
    if (path.isEmpty()) return;

    // Merge only on disk so other terminals never change this session's numbers.
    QLockFile lock(path + ".lock");
    if (!lock.tryLock(100)) return;
    auto saved = recentCommands(path, commands.limit);
    if (!saved.lines.isEmpty() && saved.lines.last() == command) return;
    saved.append(command);
    savePrivate(path, saved.lines.join('\n') + '\n');
}
}

static void printJson(QTextStream &output, const QVariantMap &display) {
    output << QString::fromUtf8(QJsonDocument::fromVariant(display).toJson(QJsonDocument::Compact)) << Qt::endl;
}

static const QStringList operations = QString(
    "+ - * / ^ % mod root sqrt square inv sign fact convert ubase toq toqpi eval pi euler tau phi random "
    "ln log logx exp ten deg rad sin cos tan asin acos atan "
    "sinh cosh tanh asinh acosh atanh "
    "enter swap over drop pick roll lastx lastarg result clear undo redo "
    "stoA stoB stoC stoD stoE stoF A B C D E F "
    "bin oct dec hex stws rcws r2b b2r and or xor not nand nor "
    "shl shr asr rol ror maskl maskr bset bclr btst popcount tsec tmsc"
).split(' ');

static const QStringList reports{"stack", "regs", "status", "vars"};
static const QStringList variableActions{"sto", "rcl", "purg"};

static QString variableName(QString token) {
    if (token.size() >= 2 && token.startsWith("'") && token.endsWith("'"))
        token = token.sliced(1, token.size() - 2);
    static const QStringList reserved{"help", "history", "results", "quit", "e"};
    if (operations.contains(token) || Backend::statisticsKeys.contains(token) ||
        variableActions.contains(token) || reports.contains(token) || reserved.contains(token))
        return {};
    return token;
}

namespace {
// libedit's callbacks have no user-data argument. Refresh names before each prompt.
QStringList variableNames;
QStringList matches;

char *nextMatch(const char *, int index) {
    // libedit takes ownership of each returned C string.
    return index < matches.size() ? strdup(matches[index].toUtf8().constData()) : nullptr;
}

char **complete(const char *text, int start, int) {
    rl_attempted_completion_over = 1;
    const QString prefix = QString::fromUtf8(text);
    matches.clear();
    auto offer = [&](const QString &candidate) {
        if (candidate.startsWith(prefix)) matches.append(candidate);
    };
    if (QString::fromUtf8(rl_line_buffer, start).trimmed() == ":full") {
        for (const auto &target : {"regs", "results", "stack", "vars"}) offer(target);
        return rl_completion_matches(text, nextMatch);
    }
    const auto separator = prefix.indexOf('_');
    // libedit can leave the opening quote outside the replacement span.
    if (start > 0 && rl_line_buffer[start - 1] == '\'') {
        for (const auto &name : variableNames) offer(name + "'");
    } else if (separator > 0 && !prefix.front().isLetter() && !prefix.startsWith("'")) {
        const auto number = prefix.left(separator + 1);
        for (const auto &symbol : Decimal::unitSymbols()) offer(number + symbol);
    } else if (prefix.startsWith("'")) {
        for (const auto &name : variableNames) offer("'" + name + "'");
    } else {
        static const QStringList commands = operations + Backend::statisticsKeys + variableActions + reports;
        for (const auto &command : commands) offer(command);
        const bool topic = QString::fromUtf8(rl_line_buffer, start).trimmed() == "help";
        if (!topic)
            for (const auto &name : variableNames) offer(name);
        if (start == 0 || topic) {
            for (const auto &command : {"help", "history", "results", "quit", ":run", ":full"}) offer(command);
        }
    }
    matches.sort();
    return rl_completion_matches(text, nextMatch);
}
}

static int keySession(Backend &engine, const QStringList &keys, QTextStream &input, QTextStream &output) {
    auto press = [&](const QString &key) {
        const auto action = key.section(' ', 0, 0);
        const auto payload = key.section(' ', 1);
        const auto event = engine.press(action, variableActions.contains(action) ? variableName(payload) : payload);
        auto display = engine.display();
        if (!event.copyText.isEmpty()) display.insert("copyText", event.copyText);
        return display;
    };
    if (keys.isEmpty()) {
        QString line;
        while (input.readLineInto(&line)) printJson(output, press(line));
    } else {
        QVariantMap display;
        for (const auto &key : keys) display = press(key);
        printJson(output, display);
    }
    return engine.error().isEmpty() ? 0 : 1;
}

struct Palette {
    bool enabled;

    QString label(const QString &text) const { return style(text, "\033[36m"); }
    QString result(const QString &text) const { return style(text, "\033[1;32m"); }
    QString error(const QString &text) const { return style(text, "\033[31m"); }

    QByteArray prompt(const QString &session) const {
        QByteArray text = "omarpn";
        if (!session.isEmpty()) text += "[" + session.toLatin1() + "]";
        text += ">";
        // libedit must exclude the escape sequences from its cursor offsets.
        return enabled ? "\001\033[1;36m\002" + text + "\001\033[0m\002 " : text + " ";
    }

private:
    QString style(const QString &text, const char *code) const {
        return enabled ? QString::fromLatin1(code) + text + "\033[0m" : text;
    }
};

static bool help(QTextStream &out, QTextStream &errors, const QString &topic) {
    if (!topic.isEmpty()) {
        const auto entry = commandHelp(topic);
        if (entry.usage.isEmpty()) {
            errors << QObject::tr("Unknown help topic: %1").arg(topic) << Qt::endl;
            return false;
        }
        out << entry.usage << '\n';
        if (!entry.note.isEmpty()) out << entry.note << '\n';
        if (!entry.example.isEmpty()) out << QObject::tr("Example") << "  " << entry.example << '\n';
        return true;
    }
    out << "omarpn-cli [--fresh | --session NAME] [--no-config | --no-startup] [--no-color] [--full]\n"
           "omarpn-cli [--full | --json] (--file | -f) PATH\n"
           "omarpn-cli --list-sessions\n"
           "omarpn-cli [--full | --json] 12 3 / ...\n"
           "omarpn-cli 100_km 1_mi convert\n"
           "omarpn-cli --keys [1 2 enter 3 / ...]\n"
           "omarpn-cli '3 square 4 square + sqrt'  →  5\n\n";
    int width = 0;
    for (const auto &op : operations + Backend::statisticsKeys) {
        if (width + op.size() > 72) {
            out << '\n';
            width = 0;
        }
        out << op << ' ';
        width += op.size() + 1;
    }
    out << "\n'name' sto   'name' rcl   'name' purg\nstack regs status vars\nhelp [command]   help sqrt   :run PATH   :full [N | stack | regs | vars | results]\nresults [N | text]   N result\nhistory [N] !! !42 !-3 !sin !?sqrt? quit\n"
        << "Ctrl+R  " << QObject::tr("Search history backward") << '\n';
    return true;
}

int main(int argc, char **argv) {
    QCoreApplication app(argc, argv);
    Backend engine;
    QTextStream input(stdin), output(stdout), errors(stderr);
    auto args = app.arguments().mid(1);
    if (args.value(0) == "--keys")
        return keySession(engine, args.mid(1), input, output);
    const bool noConfig = args.removeAll("--no-config") > 0;
    const bool noStartup = args.removeAll("--no-startup") > 0;
    QString scriptPath;
    const auto fileOption = args.indexOf(QRegularExpression("^(--file|-f)$"));
    if (fileOption >= 0) {
        const auto path = args.value(fileOption + 1);
        if (path.isEmpty() || path.startsWith("--") || path == "-f") {
            errors << "omarpn-cli [--full | --json] --file PATH" << Qt::endl;
            return 1;
        }
        args.remove(fileOption, 2);
        args.removeAll("--no-color");
        args.removeAll("--fresh");
        if (!args.isEmpty() && !(args.size() == 1 && (args.first() == "--json" || args.first() == "--full"))) {
            errors << "omarpn-cli [--full | --json] --file PATH" << Qt::endl;
            return 1;
        }
        scriptPath = path;
    }
    const QString sessionsRoot = stateDirectory() + "/sessions";
    if (args.value(0) == "--list-sessions") {
        if (args.size() != 1) {
            errors << "omarpn-cli --list-sessions" << Qt::endl;
            return 1;
        }
        const QDir dir(sessionsRoot);
        for (const auto &name : dir.entryList(QDir::Dirs | QDir::NoDotAndDotDot | QDir::NoSymLinks, QDir::Name))
            if (validSessionName(name)) output << name << '\n';
        return 0;
    }
    QString sessionName;
    const auto sessionOption = args.indexOf("--session");
    if (sessionOption >= 0) {
        sessionName = args.value(sessionOption + 1);
        if (!validSessionName(sessionName)) {
            errors << QObject::tr("Invalid session name") << ": --session NAME" << Qt::endl;
            return 1;
        }
        args.remove(sessionOption, 2);
    }
    const bool fresh = args.removeAll("--fresh") > 0;
    const bool noColor = args.removeAll("--no-color") > 0;
    const auto first = args.value(0).simplified().section(' ', 0, 0);
    if (first == "--help" || first == "-h" || first == "help")
        return help(output, errors, args.join(' ').simplified().section(' ', 1)) ? 0 : 1;
    const bool full = args.value(0) == "--full";
    const bool json = args.value(0) == "--json";
    if (full || json) args.removeFirst();
    const bool interactive = scriptPath.isEmpty() && !json && args.isEmpty() && isatty(fileno(stdin)) && isatty(fileno(stdout));
    if (!sessionName.isEmpty() && (fresh || !interactive)) {
        errors << QObject::tr("Named sessions require an interactive terminal without --fresh.") << Qt::endl;
        return 1;
    }
    Config config;
    if (interactive && !noConfig) {
        config.load(errors);
        if (!fresh && sessionName.isEmpty()) sessionName = config.session;
        engine.startSession(config.defaults);
        engine.configure("significant", config.precision);
    }
    const auto term = qgetenv("TERM");
    const Palette colors{interactive && !noColor && qgetenv("NO_COLOR").isEmpty()
                         && config.color != "never" && term != "dumb"
                         && (!term.isEmpty() || config.color == "always")};
    const Palette diagnostics{colors.enabled && isatty(fileno(stderr))};
    QString report;
    auto snapshot = [&] {
        auto display = engine.display();
        display.insert("variables", engine.variables());
        if (report == "regs") {
            QVariantMap registers;
            const auto values = engine.memory();
            for (int i = 0; i < values.size(); ++i)
                registers.insert(QString("ABCDEF").at(i), values[i]);
            display.insert("registers", registers);
        }
        printJson(output, display);
    };
    bool startingUp = false;
    auto evaluate = [&](const QString &line, const QString &path = {}, qsizetype lineNumber = 0) {
        const auto tokens = line.simplified().split(' ', Qt::SkipEmptyParts);
        for (int i = 0; i < tokens.size(); ++i) {
            const auto &token = tokens[i];
            report.clear();
            if (i == tokens.size() - 1 && reports.contains(token)) {
                report = token;
                break;
            }
            static const QRegularExpression index("^[+-]?[0-9]+$");
            if (tokens.value(i + 1) == "result" && !variableActions.contains(tokens.value(i + 2)) &&
                index.match(token).hasMatch()) {
                // A literal lookup is one undoable push. Failed lookups leave no index behind.
                engine.press("result", token);
                ++i;
            } else if (variableActions.contains(tokens.value(i + 1))) {
                engine.press(tokens[++i], variableName(token));
            } else if (operations.contains(token) || Backend::statisticsKeys.contains(token) || variableActions.contains(token)) {
                engine.press(token);
            } else {
                engine.press("paste", token);
            }
            if (!engine.error().isEmpty()) {
                if (json) snapshot();
                if (!path.isEmpty()) errors << path << ':' << lineNumber << ": ";
                if (!json || !path.isEmpty()) errors << diagnostics.error(token + ": " + engine.error()) << Qt::endl;
                return false;
            }
        }
        if (interactive && !startingUp) {
            // Reports may follow a calculation. Only record the expression itself.
            const auto expression = tokens.mid(0, tokens.size() - !report.isEmpty());
            static const QStringList controls = QString(
                "undo redo clear drop enter swap over pick roll result lastx lastarg sto purg "
                "stoA stoB stoC stoD stoE stoF deg rad bin oct dec hex stws sig+ clsig"
            ).split(' ');
            if (!expression.isEmpty() && !controls.contains(expression.last()))
                engine.recordResult(expression.join(' '));
        }
        return true;
    };
    auto runScript = [&](const QString &path) {
        QFile script(path);
        if (!script.open(QIODevice::ReadOnly | QIODevice::Text)) {
            errors << path << ": " << script.errorString() << Qt::endl;
            return false;
        }
        QTextStream lines(&script);
        qsizetype lineNumber = 0;
        QString line;
        report.clear();
        while (lines.readLineInto(&line)) {
            ++lineNumber;
            if (lineNumber == 1 && line.startsWith("#!")) continue;
            // A bare # starts a comment. #FFh and other word literals are operands.
            static const QRegularExpression comment(R"((?:^|\s)#(?=\s|$))");
            const auto start = line.indexOf(comment);
            if (start >= 0) line.truncate(start);
            if (!line.trimmed().isEmpty() && !evaluate(line, path, lineNumber)) return false;
        }
        if (script.error() != QFileDevice::NoError) {
            errors << path << ": " << script.errorString() << Qt::endl;
            return false;
        }
        return true;
    };
    auto print = [&](const QString &target, bool stored, int selected = 0) {
        if (target == "status") {
            const auto display = engine.display();
            output << colors.label(QObject::tr("Angle")) << " = " << (engine.degrees() ? "DEG" : "RAD") << '\n'
                   << colors.label(QObject::tr("Base")) << " = " << display.value("base").toString() << '\n'
                   << colors.label(QObject::tr("Word size (bits)")) << " = " << display.value("wordSize").toInt() << '\n'
                   << colors.label(QObject::tr("Significant digits")) << " = "
                   << (stored ? QString("--full") : engine.options().value("significant").toString()) << '\n'
                   << colors.label(QObject::tr("Stack depth")) << " = " << display.value("depth").toInt() << '\n'
                   << colors.label(QObject::tr("Observations")) << " = " << display.value("observations").toInt() << '\n';
            return;
        }
        if (target == "regs") {
            const auto values = engine.memory(stored);
            for (int i = 0; i < values.size(); ++i)
                output << colors.label(QString("ABCDEF").at(i)) << " = " << values[i] << '\n';
            return;
        }
        if (target == "vars") {
            const auto vars = engine.variables(stored);
            for (auto it = vars.cbegin(); it != vars.cend(); ++it)
                output << colors.label(it.key()) << " = " << it.value().toString() << '\n';
            return;
        }
        const auto rows = engine.rows(stored);
        if (rows.isEmpty()) {
            if (target == "stack" || selected) output << QObject::tr("Empty stack") << '\n';
            return;
        }
        if (selected > rows.size()) {
            errors << diagnostics.error(QObject::tr("Invalid stack level")) << Qt::endl;
            return;
        }
        if (interactive || target == "stack") {
            const auto start = selected ? rows.size() - selected
                : target == "stack" ? 0 : qMax<qsizetype>(0, rows.size() - config.stackDepth);
            const auto end = selected ? start + 1 : rows.size();
            for (auto i = start; i < end; ++i) {
                const auto level = rows.size() - i;
                const QString label = level == 1 ? "X 1" : level == 2 ? "Y 2"
                    : QString::number(level).rightJustified(3);
                output << colors.label(label) << "  "
                       << (level == 1 ? colors.result(rows[i]) : rows[i]) << '\n';
            }
        } else {
            output << rows.last() << Qt::endl;
        }
    };
    if (!scriptPath.isEmpty()) {
        if (!runScript(scriptPath)) return 1;
    } else if (!args.isEmpty()) {
        if (!evaluate(args.join(' '))) return 1;
    } else {
        QString history, session;
        History commands(config.historySize);
        QByteArray lastState;
        if (interactive && !fresh) {
            const auto dir = sessionName.isEmpty() ? stateDirectory() : sessionsRoot + "/" + sessionName;
            if (!sessionName.isEmpty() && (QFileInfo(sessionsRoot).isSymLink() || QFileInfo(dir).isSymLink())) {
                errors << QObject::tr("Invalid session name") << ": " << sessionName << Qt::endl;
                return 1;
            }
            if (QDir().mkpath(dir)) {
                history = dir + "/history";
                session = dir + "/session";
                QFile saved(session);
                if (saved.open(QIODevice::ReadOnly)) engine.restore(saved.readAll());
                else if (!sessionName.isEmpty() && saved.exists()) {
                    errors << session << ": " << saved.errorString() << Qt::endl;
                    return 1;
                }
                lastState = engine.saveWithHistory();
            } else {
                qWarning().noquote() << dir << qt_error_string();
                if (!sessionName.isEmpty()) return 1;
            }
        }
        auto persist = [&] {
            if (session.isEmpty()) return;
            const auto state = engine.saveWithHistory();
            if (state != lastState) {
                savePrivate(session, state);
                lastState = state;
            }
        };
        if (interactive) {
            const auto startup = configDirectory() + "/startup.rpn";
            if (!noConfig && !noStartup && QFileInfo::exists(startup)) {
                const auto before = engine.save();
                const auto checkpoint = engine.saveWithHistory();
                startingUp = true;
                const bool success = runScript(startup);
                startingUp = false;
                // Reapplying identical definitions must not displace undo or erase redo.
                if (!success || engine.save() == before) engine.restore(checkpoint);
                else persist();
                if (!success) report.clear();
            }
            print(report, full);
            using_history();
            rl_parse_and_bind("bind ^R em-inc-search-prev");
            static char breaks[] = " \t\n";
            rl_completer_word_break_characters = breaks;
            rl_attempted_completion_function = complete;
            rl_completion_query_items = 200;
            stifle_history(config.historySize);
            if (!history.isEmpty()) commands = recentCommands(history, config.historySize);
            for (const auto &command : commands.lines) add_history(command.constData());
        }
        const auto prompt = colors.prompt(sessionName);
        QString line;
        while (true) {
            if (interactive) {
                output.flush();
                variableNames = engine.variables(true).keys();
                char *entry = readline(prompt.constData());
                if (!entry) break;
                line = QString::fromUtf8(entry);
                std::free(entry);
            } else if (!input.readLineInto(&line)) {
                break;
            }
            line = line.trimmed();
            if (line.isEmpty()) continue;
            if (interactive && line.startsWith('!') && line.size() > 1 && !line[1].isSpace()) {
                const auto match = commands.lookup(line.mid(1).toUtf8());
                if (match.isEmpty()) {
                    errors << diagnostics.error(line + ": " + QObject::tr("History entry not found")) << Qt::endl;
                    continue;
                }
                line = QString::fromUtf8(match);
                output << line << Qt::endl;
            }
            if (interactive && line == "quit") break;
            const auto command = line.simplified().section(' ', 0, 0);
            const auto argument = line.simplified().section(' ', 1);
            if (interactive && command == ":full" && argument != "results") {
                if (argument == "stack" || argument == "regs" || argument == "vars") {
                    print(argument, true);
                } else {
                    const int level = argument.isEmpty() ? 1 : argument.toInt();
                    if (level < 1) errors << diagnostics.error(QObject::tr("Invalid stack level")) << Qt::endl;
                    else print("stack", true, level);
                }
                continue;
            }
            if (interactive && (command == "results" || command == ":full")) {
                const auto query = command == ":full" ? QString() : argument;
                bool numeric;
                const int count = query.toInt(&numeric);
                if (numeric && count < 0) {
                    errors << diagnostics.error("results [N | text]") << Qt::endl;
                    continue;
                }
                const auto rows = engine.results(full || command == ":full");
                bool found = false;
                for (int i = numeric ? qMax(0, int(rows.size()) - count) : 0; i < rows.size(); ++i) {
                    const auto &row = rows[i];
                    if (!numeric && !row.expression.contains(query, Qt::CaseInsensitive)) continue;
                    output << colors.label(QString::number(row.number).rightJustified(5)) << "  "
                           << row.expression << "  →  " << colors.result(row.value) << '\n';
                    found = true;
                }
                if (!found && !(numeric && count == 0)) output << QObject::tr("No matching results") << '\n';
                continue;
            }
            if (interactive && command == "history") {
                bool ok = true;
                const int count = line == "history" ? config.historySize
                    : line.simplified().section(' ', 1).toInt(&ok);
                if (!ok || count < 0) {
                    errors << diagnostics.error("history [N]") << Qt::endl;
                    continue;
                }
                for (int i = qMax(0, int(commands.lines.size()) - count); i < commands.lines.size(); ++i)
                    output << colors.label(QString::number(commands.first + i).rightJustified(5)) << "  " << commands.lines[i] << '\n';
                continue;
            }
            if (interactive) remember(history, commands, line.toUtf8());
            if (interactive && command == "help") {
                help(output, errors, line.mid(4).simplified());
                continue;
            }
            if (interactive && command == ":run") {
                auto path = line.mid(4).trimmed();
                if (path.isEmpty()) {
                    errors << diagnostics.error(":run PATH") << Qt::endl;
                    continue;
                }
                if (path.startsWith("~/")) path.replace(0, 1, QDir::homePath());
                const auto before = engine.saveWithHistory();
                if (!runScript(path)) {
                    engine.restore(before);
                    continue;
                }
            } else if (!evaluate(line) && !interactive) return 1;
            persist();
            if (interactive) print(report, full);
        }
    }
    if (json) snapshot();
    else if (!interactive) print(report, full);
    return 0;
}
