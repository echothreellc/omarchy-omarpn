#include "backend.h"
#include "clihelp.h"
#include "clisessions.h"
#include "clieditor.h"
#include "decimal.h"
#include "hp48.h"
#include <QCoreApplication>
#include <QDir>
#include <QFile>
#include <QFileInfo>
#include <QJsonDocument>
#include <QRegularExpression>
#include <QTextStream>
#include <QThread>

#include <cwchar>
#include <sys/ioctl.h>
#include <unistd.h>

namespace {

QString configDirectory() {
    QString root = qEnvironmentVariable("XDG_CONFIG_HOME");
    if (!QDir::isAbsolutePath(root)) root = QDir::homePath() + "/.config";
    return root + "/omarpn-cli";
}

struct Config {
    Backend::SessionDefaults defaults;
    QString session;
    QString color = "auto";
    QString prompt;
    bool highlight = true;
    int stackDepth = 10;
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
        else if (key == "angle" && (value == "deg" || value == "rad" || value == "grad"))
            defaults.angle = value == "deg" ? Backend::Angle::Degrees
                           : value == "rad" ? Backend::Angle::Radians : Backend::Angle::Grads;
        else if (key == "base") {
            static const QMap<QString, int> bases{{"bin", 2}, {"oct", 8}, {"dec", 10}, {"hex", 16}};
            if (!bases.contains(value)) return false;
            defaults.base = bases.value(value);
        } else if (key == "color" && (value == "auto" || value == "never" || value == "always")) color = value;
        else if (key == "highlight" && (value == "on" || value == "off")) highlight = value == "on";
        else if (key == "prompt") {
            static const QRegularExpression format(
                R"(\A(?:[^{}\p{Cc}\p{Zl}\p{Zp}]|\{(?:session|angle|base|depth|word_size)\})+\z)");
            if (!format.match(value).hasMatch()) return false;
            prompt = value;
        } else if (key == "default_session" && CliSessions::validName(value)) session = value;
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
                       << QObject::tr("Invalid setting") << ": " << line.remove(QRegularExpression(R"(\p{Cc})")) << Qt::endl;
        }
    }
};

}

static void printJson(QTextStream &output, const QVariantMap &display) {
    output << QString::fromUtf8(QJsonDocument::fromVariant(display).toJson(QJsonDocument::Compact)) << Qt::endl;
}

namespace {
// libedit's callbacks have no user-data argument. Refresh names before each prompt.
QStringList variableNames, programNames;
bool continuing = false;
bool freshSession = false;

QStringList complete(const QString &before, const QString &prefix) {
    QStringList matches;
    auto offer = [&](const QString &candidate) {
        if (candidate.startsWith(prefix)) matches.append(candidate);
    };
    if (continuing && before.isEmpty() && prefix.startsWith(':')) {
        for (const auto &word : {":show", ":back", ":cancel"}) offer(word);
        return matches;
    }
    if (before.section(' ', 0, 0) == ":session") {
        for (const auto &word : CliSessions::completions(before, freshSession)) offer(word);
        return matches;
    }
    if (before == ":full") {
        for (const auto &target : {"regs", "results", "stack", "vars"}) offer(target);
        return matches;
    }
    const auto separator = prefix.indexOf('_');
    if (separator > 0 && !prefix.front().isLetter() && !prefix.startsWith("'")) {
        const auto number = prefix.left(separator + 1);
        for (const auto &symbol : Decimal::unitSymbols()) offer(number + symbol);
    } else if (prefix.startsWith("'")) {
        for (const auto &name : variableNames) offer("'" + name + "'");
    } else {
        static const QStringList commands = Backend::operations + Backend::statisticsKeys + Backend::variableActions + Backend::reports + Backend::controlWords;
        for (const auto &command : commands) offer(command);
        if (before.contains('{')) {
            const auto words = Backend::tokenize(before, false);
            if (words.count("{") > words.count("}"))
                for (const auto &flag : Backend::inputFlags) offer(flag);
        }
        const bool topic = before == "help";
        for (const auto &name : topic ? programNames : variableNames) offer(name);
        if ((before.isEmpty() && !continuing) || topic) {
            for (const auto &command : {"help", "history", "results", "quit", ":run", ":full", ":session"}) offer(command);
        }
    }
    matches.removeDuplicates();
    matches.sort();
    return matches;
}
}

static int keySession(Backend &engine, const QStringList &keys, QTextStream &input, QTextStream &output) {
    auto press = [&](const QString &key) {
        const auto action = key.section(' ', 0, 0);
        const auto payload = key.section(' ', 1);
        const auto event = engine.press(action == "sign" ? "neg" : action, Backend::variableActions.contains(action) ? Backend::variableName(payload) : payload);
        auto display = engine.display();
        const auto typed = engine.typedValues();
        if (!typed.isEmpty()) display.insert("typed", typed);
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
    QString hidden(qsizetype count) const {
        return style("  ⋮  " + QObject::tr("%1 more").arg(count), "\033[2;36m");
    }
    QString result(const QString &text) const { return style(text, "\033[1;32m"); }
    QString error(const QString &text) const { return style(text, "\033[31m"); }

    QByteArray prompt(QString format, const QString &session, const Backend &engine, bool fresh) const {
        if (format.isEmpty()) format = session.isEmpty() ? "omarpn>" : "omarpn[{session}]>";
        format.replace("{session}", fresh ? QObject::tr("(fresh)")
                                         : session.isEmpty() ? QObject::tr("(unnamed)") : session);
        if (format.contains('{')) {
            const auto display = engine.display();
            format.replace("{angle}", engine.angleUnit())
                  .replace("{base}", display.value("base").toString())
                  .replace("{depth}", display.value("depth").toString())
                  .replace("{word_size}", display.value("wordSize").toString());
        }
        return styledPrompt(format.toUtf8());
    }

    QByteArray styledPrompt(const QByteArray &text) const {
        // libedit must exclude the escape sequences from its cursor offsets.
        return enabled ? "\001\033[1;36m\001" + text + "\001\033[0m\001 " : text + " ";
    }

private:
    QString style(const QString &text, const char *code) const {
        return enabled ? QString::fromLatin1(code) + text + "\033[0m" : text;
    }
};

// Only move over rows printed by this submission. After a resize or a
// possibly wrapped response, start a new frame below the old one.
struct ProgramScreen {
    QTextStream &out;
    Palette border;
    bool ansi;
    bool shown = false;
    int columns = 0;
    int rows = 0;
    int frameRows = 0;
    int promptRows = 0;

    static int cells(const QString &text) {
        const auto chars = text.toStdWString();
        return wcswidth(chars.data(), chars.size());
    }

    void reset() {
        shown = false;
        columns = 0;
        promptRows = 0;
    }

    void draw(QStringList lines, bool final = false) {
        constexpr int width = 22;
        const int height = lines.size() + 2;
        winsize size{};
        bool framed = ansi && (!final || shown) && ioctl(STDOUT_FILENO, TIOCGWINSZ, &size) == 0
                   && size.ws_col > width + 4 && size.ws_row > height;
        QStringList padded;
        if (framed) {
            for (const auto &line : lines) {
                const int n = cells(line);
                if (n < 0 || n > width) {
                    framed = false;
                    break;
                }
                padded.append(line + QString(width - n, ' '));
            }
        }
        if (framed && columns == size.ws_col && rows == size.ws_row && height == frameRows) {
            for (int i = 0; i < promptRows; ++i) out << "\033[1A\r\033[2K";
            out << "\033[" << height << "A\r";
        } else if (shown) out << '\n';

        shown = true;
        promptRows = 0;
        columns = framed ? size.ws_col : 0;
        rows = size.ws_row;
        frameRows = height;
        if (!framed) {
            while (!lines.isEmpty() && lines.last().isEmpty()) lines.removeLast();
            if (!lines.isEmpty()) out << lines.join('\n') << '\n';
            return;
        }
        const QString bar(width + 2, QChar(0x2500));
        const auto edge = border.label("│");
        out << border.label("┌" + bar + "┐") << '\n';
        for (const auto &line : padded)
            out << edge << ' ' << line << ' ' << edge << '\n';
        out << border.label("└" + bar + "┘") << '\n';
    }

    void promptLine(const QString &text, int prefix = 0) {
        if (!columns) return;
        const int n = cells(text);
        ++promptRows;
        if (n < 0 || n + prefix >= columns || frameRows + promptRows >= rows) columns = 0;
    }
};

// Only the interactive editor assembles physical lines. The engine and
// history both receive the same single command as a one-line submission.
static bool incomplete(const QString &line) {
    static const QRegularExpression strings(R"(\x22(?:[^\x22\\]|\\.)*+\x22)");
    if (QString(line).remove(strings).count('\'') % 2) return true;
    if (line.contains('{')) {
        const auto raw = Backend::tokenize(line, false);
        if (raw.count("{") > raw.count("}")) return true;
    }
    if (!line.contains("<<") && !line.contains("«")) return false;
    const auto words = Backend::tokenize(line);
    int depth = 0;
    for (qsizetype i = 0; i < words.size(); ++i) {
        const auto &word = words[i];
        if (word == "<<" || word == "«") ++depth;
        if (word == ">>" || word == "»") {
            if (--depth < 0) return false;
        }
    }
    return depth > 0;
}

static bool readCommand(QString &line, const QByteArray &prompt, const QByteArray &more,
                        QTextStream &output) {
    QStringList draft;
    while (true) {
        continuing = !draft.isEmpty();
        if (!CliEditor::read(continuing ? more : prompt, line)) return false;
        if (continuing) {
            if (line.isEmpty()) continue;
            if (line == ":cancel") {
                line.clear();
                return true;
            }
            if (line == ":back") {
                draft.removeLast();
                continue;
            }
            if (line == ":show") {
                output << draft.join('\n') << Qt::endl;
                continue;
            }
        } else {
            const auto first = line.simplified().section(' ', 0, 0);
            if (line.startsWith(':') || line.startsWith('!') || first == "help" ||
                first == "results" || first == "history") return true;
        }
        const bool extend = line.endsWith('\\');
        if (extend) line = line.chopped(1).trimmed();
        draft.append(line);
        if (extend) continue;
        line = draft.join(' ').trimmed();
        if (!incomplete(line)) return true;
    }
}

static bool help(QTextStream &out, QTextStream &errors, const QString &topic) {
    if (topic == ":session") {
        CliSessions::help(out);
        return true;
    }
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
           "omarpn-cli (--export-hp48 | --import-hp48) PATH\n"
           "omarpn-cli --list-sessions [--json] [--no-config]\n"
           "omarpn-cli [--full | --json] 12 3 / ...\n"
           "omarpn-cli 100_km 1_mi convert\n"
           "omarpn-cli --keys [1 2 enter 3 / ...]\n"
           "omarpn-cli '3 sq 4 sq + sqrt'  →  5\n\n";
    int width = 0;
    for (const auto &op : Backend::operations + Backend::statisticsKeys) {
        if (width + op.size() > 72) {
            out << '\n';
            width = 0;
        }
        out << op << ' ';
        width += op.size() + 1;
    }
    out << "\n'cube(x)=x^3' define   3 cube   'cube(2)+1' eval\n<< 3 ^ >> 'cube' sto   3 cube   help cube\n« → a b « a b - » » 'diff' sto   10 4 diff\n<< if dup 0 < then neg end >> 'positive' sto\niferr … then … [else …] end\ncase test then … end [default] end\nstart … next   start … increment step\nfor name … next   for name … increment step   while … repeat … end   do … until … end\n'name' sto   'name' rcl   'name' purg\nstack regs status vars\nhelp [command]   help sqrt   :run PATH   :full [N | stack | regs | vars | results]\n:session [list | new | use | - | copy | rename | delete | help]\nresults [N | text]   N result\n<< ... >> name sto   ...> :show :back :cancel\nhistory [N] !! !42 !-3 !sin !?sqrt? quit\n"
        << "Ctrl+R  " << QObject::tr("Search history backward") << '\n';
    return true;
}

int main(int argc, char **argv) {
    QCoreApplication app(argc, argv);
    Backend engine;
    QTextStream input(stdin), output(stdout), errors(stderr);
    auto args = app.arguments().mid(1);
    if (args.value(0) == "--export-hp48" || args.value(0) == "--import-hp48") {
        if (args.size() != 2) {
            errors << "omarpn-cli " << args.first() << " PATH" << Qt::endl;
            return 1;
        }
        return translateHp48(args.last(), args.first() == "--import-hp48", output, errors);
    }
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
    if (args.contains("--list-sessions")) {
        const bool asJson = args.removeOne("--json");
        if (args != QStringList{"--list-sessions"}) {
            errors << "omarpn-cli --list-sessions [--json] [--no-config]" << Qt::endl;
            return 1;
        }
        Config settings;
        if (!noConfig) settings.load(errors);
        const auto names = CliSessions::names();
        const auto &preferred = settings.session;
        if (asJson) {
            // Null represents the unnamed session without reserving a user name.
            QVariantList entries{QVariant{}};
            for (const auto &name : names) entries.append(name);
            printJson(output, {{"sessions", entries},
                               {"default_session", preferred.isEmpty() ? QVariant{} : QVariant(preferred)}});
        } else {
            output << QObject::tr("(unnamed)") << '\n';
            for (const auto &name : names) {
                output << name;
                if (name == preferred) output << ' ' << QObject::tr("(default)");
                output << '\n';
            }
            if (!preferred.isEmpty() && !names.contains(preferred))
                output << preferred << ' ' << QObject::tr("(default, not saved)") << '\n';
        }
        return 0;
    }
    QString sessionName;
    const auto sessionOption = args.indexOf("--session");
    if (sessionOption >= 0) {
        sessionName = args.value(sessionOption + 1);
        if (!CliSessions::validName(sessionName)) {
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
    const bool terminal = !json && isatty(fileno(stdin)) && isatty(fileno(stdout));
    const bool interactive = terminal && scriptPath.isEmpty() && args.isEmpty();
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
        const auto typed = engine.typedValues(report == "regs");
        if (!typed.isEmpty()) display.insert("typed", typed);
        if (report == "regs") {
            QVariantMap registers;
            const auto values = engine.memory();
            for (int i = 0; i < values.size(); ++i)
                registers.insert(QString("ABCDEF").at(i), values[i]);
            display.insert("registers", registers);
        }
        printJson(output, display);
    };
    const bool ansi = terminal && !term.isEmpty() && term != "dumb" && term != "unknown";
    ProgramScreen screen{output, {ansi && !noColor && qgetenv("NO_COLOR").isEmpty()
                                  && config.color != "never"}, ansi};
    auto prompt = [&](const QString &message, QString *answer, const Backend::InputOptions &options) {
        if (engine.programDisplay().active) screen.draw(engine.programDisplay().lines);
        auto promptLine = [&](const QString &text) {
            screen.promptLine(text);
            output << text << '\n';
        };
        if (options.retry) promptLine(QObject::tr("Invalid syntax"));
        if (!message.isEmpty()) promptLine(message);
        if (!answer) promptLine(QObject::tr("Press Enter to continue"));
        output.flush();
        QString acknowledgement;
        auto &reply = answer ? *answer : acknowledgement;
        const bool submitted = CliEditor::readResponse(reply, options.cursor, options.overwrite);
        if (submitted) screen.promptLine(reply, 2); // libedit's "> " prompt
        else {
            screen.reset();
            output << Qt::endl;
        }
        return submitted;
    };
    auto attachProgramIO = [&] {
        if (terminal) engine.setProgramPrompt(prompt);
        engine.setProgramWait([&](int timeout) {
            if (terminal && timeout && engine.programDisplay().active) {
                screen.draw(engine.programDisplay().lines);
                output.flush();
            }
            if (timeout <= 0) return terminal ? CliEditor::readKey(timeout < 0) : 0;
            QThread::msleep(timeout);
            return 0;
        });
    };
    // Attach only to user-initiated runs, never startup scripts or machine output.
    if (!json && !interactive) attachProgramIO();
    bool startingUp = false;
    auto evaluate = [&](Backend &target, const QString &line, const QString &path = {}, qsizetype lineNumber = 0) {
        const auto tokens = Backend::tokenize(line);
        for (int i = 0; i < tokens.size(); ++i) {
            const auto &token = tokens[i];
            report.clear();
            if (i == tokens.size() - 1 && Backend::reports.contains(token)) {
                report = token;
                break;
            }
            const auto step = target.instruction(tokens, i);
            target.press(step.action, step.payload);
            if (!target.error().isEmpty()) {
                screen.reset();
                if (json) snapshot();
                if (!path.isEmpty()) errors << path << ':' << lineNumber << ": ";
                if (!json || !path.isEmpty()) errors << diagnostics.error(token + ": " + target.error()) << Qt::endl;
                return false;
            }
        }
        if (interactive && !startingUp) {
            // Reports may follow a calculation. Only record the expression itself.
            const auto expression = tokens.mid(0, tokens.size() - !report.isEmpty());
            static const QStringList controls = QString(
                "msgbox disp cllcd freeze undo redo clear drop dup enter swap over pick roll result lastx lastarg sto purg define "
                "stoA stoB stoC stoD stoE stoF deg rad grad bin oct dec hex stws sig+ clsig stosig colsig xcol ycol bestfit"
            ).split(' ');
            if (!expression.isEmpty() && !controls.contains(expression.last()) && !Backend::fitModels.contains(expression.last()))
                target.recordResult(expression.join(' '));
        }
        return true;
    };
    auto runScript = [&](Backend &target, const QString &path) {
        QFile script(path);
        if (!script.open(QIODevice::ReadOnly | QIODevice::Text)) {
            errors << path << ": " << script.errorString() << Qt::endl;
            return false;
        }
        QTextStream lines(&script);
        qsizetype lineNumber = 0, firstLine = 0;
        QStringList pending;
        int depth = 0;
        QString line;
        report.clear();
        while (lines.readLineInto(&line)) {
            ++lineNumber;
            if (lineNumber == 1 && line.startsWith("#!")) continue;
            // A bare # starts a comment. #FFh and other word literals are operands.
            for (const auto &word : Backend::tokenize(line, false)) {
                if (word == "#") break;
                if (pending.isEmpty()) firstLine = lineNumber;
                pending.append(word);
                if (word == "<<" || word == "«" || word == "{") ++depth;
                if (word == ">>" || word == "»" || word == "}") --depth;
            }
            if (depth > 0 || pending.isEmpty()) continue;
            if (!evaluate(target, pending.join(' '), path, firstLine)) return false;
            pending.clear();
            depth = 0;
        }
        if (script.error() != QFileDevice::NoError) {
            errors << path << ": " << script.errorString() << Qt::endl;
            return false;
        }
        return pending.isEmpty() || evaluate(target, pending.join(' '), path, firstLine);
    };
    auto print = [&](const QString &target, bool stored, int selected = 0) {
        if (target == "status") {
            const auto display = engine.display();
            output << colors.label(QObject::tr("Angle")) << " = " << engine.angleUnit() << '\n'
                   << colors.label(QObject::tr("Base")) << " = " << display.value("base").toString() << '\n'
                   << colors.label(QObject::tr("Word size (bits)")) << " = " << display.value("wordSize").toInt() << '\n'
                   << colors.label(QObject::tr("Significant digits")) << " = "
                   << (stored ? QString("--full") : engine.options().value("significant").toString()) << '\n'
                   << colors.label(QObject::tr("Stack depth")) << " = " << display.value("depth").toInt() << '\n'
                   << colors.label(QObject::tr("Observations")) << " = " << display.value("observations").toInt() << '\n';
            output << colors.label(QObject::tr("Fit model")) << " = " << display.value("fitModel").toString() << '\n';
            if (display.value("complexMode") == "POLAR") output << "POLAR\n";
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
        if (target.isEmpty() && !selected && engine.error().isEmpty()) {
            const auto &lcd = engine.programDisplay();
            auto visible = lcd.visibleLines();
            if (!visible.isEmpty()) {
                screen.draw(visible, true);
                if (lcd.mask & 2) return;
            }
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
            if (!selected && start > 0) output << colors.hidden(start) << '\n';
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
        if (!runScript(engine, scriptPath)) return 1;
    } else if (!args.isEmpty()) {
        if (!evaluate(engine, args.join(' '))) return 1;
    } else {
        CliSessions sessions(engine, config.defaults, config.historySize, config.session, output, errors);
        const auto &commands = sessions.history();
        auto startup = [&](Backend &target) {
            const auto path = configDirectory() + "/startup.rpn";
            if (noConfig || noStartup || !QFileInfo::exists(path)) return true;
            const auto before = target.save();
            const auto checkpoint = target.saveWithHistory();
            startingUp = true;
            const bool success = runScript(target, path);
            startingUp = false;
            // Reapplying identical definitions must not displace undo or erase redo.
            if (!success || target.save() == before) target.restore(checkpoint);
            if (!success) report.clear();
            return success;
        };
        if (interactive) {
            freshSession = fresh;
            if (!fresh && !sessions.open(sessionName)) return 1;
            startup(engine);
            attachProgramIO();
            sessions.persist();
            print(report, full);
            CliEditor::setup(engine, complete, colors.enabled && config.highlight);
            sessions.reloadEditor();
        }
        QString line;
        while (true) {
            if (interactive) {
                output.flush();
                variableNames = engine.variables(true).keys();
                programNames.clear();
                for (const auto &name : variableNames)
                    if (!engine.program(name).isEmpty()) programNames.append(name);
                const auto prompt = colors.prompt(config.prompt, sessions.name(), engine, fresh);
                if (!readCommand(line, prompt, colors.styledPrompt("...>"), output)) break;
            } else if (!input.readLineInto(&line)) {
                break;
            }
            line = line.trimmed();
            if (line.isEmpty()) continue;
            if (interactive) {
                screen.reset();
                engine.resetProgramDisplay();
            }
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
            if (interactive && command == ":session") {
                if (sessions.manage(argument, startup)) print({}, full);
                continue;
            }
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
            if (interactive) sessions.remember(line.toUtf8());
            if (interactive && command == "help") {
                sessions.persist();
                const auto source = engine.program(argument);
                if (source.isEmpty()) help(output, errors, argument);
                else output << argument << " = " << source << Qt::endl;
                continue;
            }
            if (interactive && command == ":run") {
                sessions.persist();
                auto path = line.mid(4).trimmed();
                if (path.isEmpty()) {
                    errors << diagnostics.error(":run PATH") << Qt::endl;
                    continue;
                }
                if (path.startsWith("~/")) path.replace(0, 1, QDir::homePath());
                const auto before = engine.saveWithHistory();
                if (!runScript(engine, path)) {
                    engine.restore(before);
                    continue;
                }
            } else if (!evaluate(engine, line) && !interactive) return 1;
            sessions.persist();
            if (interactive) print(report, full);
        }
        if (!sessions.persist()) return 1;
    }
    if (json) snapshot();
    else if (!interactive) print(report, full);
    return 0;
}
