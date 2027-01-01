#include "shellcompletion.h"
#include "version.h"
#include "launchoptions.h"
#include "backend.h"
#include "terminal.h"
#include "askstyle.h"
#include "modelprompt.h"
#include "terminalinput.h"
#include "clieditor.h"
#include "hp48.h"
#include <QCoreApplication>
#include <QJsonDocument>
#include <QTextStream>
#include <QThread>

#include <cwchar>
#include <poll.h>
#include <csignal>
#include <sys/ioctl.h>
#include <termios.h>
#include <unistd.h>

namespace {
volatile std::sig_atomic_t interrupted = 0;
void interruptRequest(int) { interrupted = 1; }

void waitForModel(Terminal::Llm::Client &client) {
    struct sigaction handler{}, previous{};
    handler.sa_handler = interruptRequest;
    sigemptyset(&handler.sa_mask);
    interrupted = 0;
    if (sigaction(SIGINT, &handler, &previous)) return;
    termios saved{};
    if (tcgetattr(STDIN_FILENO, &saved)) {
        sigaction(SIGINT, &previous, nullptr);
        return;
    }
    auto mode = saved;
    mode.c_lflag &= ~(ICANON | ECHO | ISIG);
    mode.c_cc[VMIN] = 1;
    mode.c_cc[VTIME] = 0;
    if (tcsetattr(STDIN_FILENO, TCSANOW, &mode)) {
        sigaction(SIGINT, &previous, nullptr);
        return;
    }
    pollfd terminal{STDIN_FILENO, POLLIN, 0};
    while (client.busy() && !interrupted) {
        QCoreApplication::processEvents();
        if (client.busy() && poll(&terminal, 1, 20) != 0) {
            char key;
            if (terminal.revents != POLLIN || ::read(STDIN_FILENO, &key, 1) != 1 ||
                key == 3 || key == 4 || key == 7 || key == 27) break;
        }
    }
    tcsetattr(STDIN_FILENO, TCSAFLUSH, &saved);
    sigaction(SIGINT, &previous, nullptr);
}
}

static void printJson(QTextStream &output, const QVariantMap &display) {
    output << QString::fromUtf8(QJsonDocument::fromVariant(display).toJson(QJsonDocument::Compact)) << Qt::endl;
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

    QString bold(const QString &text) const { return style(text, "\033[1m"); }
    QString dim(const QString &text) const { return style(text, "\033[2m"); }
    QString label(const QString &text) const { return style(text, "\033[36m"); }
    QString checklist(const QString &text, const QStringList &completed = {}) const {
        if (!enabled) return text;
        auto lines = text.split('\n');
        for (auto &line : lines) {
            const Terminal::AskRowStyle row(line);
            const auto code = row.mark == u'✓' ? "\033[32m" : row.mark == u'✗' ? "\033[31m" :
                              row.mark == u'○' ? "\033[33m" : nullptr;
            if (!code) continue;
            const bool saved = completed.contains(line);
            if (row.command >= 0) line = line.left(row.command) + bold(line.mid(row.command));
            line = "  " + style(row.mark, code) + (saved ? dim(line.mid(3)) : line.mid(3));
        }
        return lines.join('\n');
    }
    QString confirmationPrompt(bool remember = false) const {
        return "[" + style("y", "\033[32m") + "/" + bold("N") + (remember ? "/always]" : "]") + label("?") + " ";
    }
    QString questionPrompt(const Terminal::Llm::QuestionDestination &target) const {
        using Terminal::Llm::ConsentStyle;
        auto paint = [&](const QString &text, ConsentStyle kind) {
            switch (kind) {
            case ConsentStyle::Heading: return bold(text);
            case ConsentStyle::Secure: return result(text);
            case ConsentStyle::Warning: return error(text);
            case ConsentStyle::Cost: return style(text, "\033[33m");
            default: return text;
            }
        };
        QStringList lines;
        Terminal::Llm::questionPrompt(target,
            [&](const QString &text, ConsentStyle kind = ConsentStyle::Plain) {
                lines << paint(text, kind);
            },
            [&](const QString &key, const QString &value, ConsentStyle kind = ConsentStyle::Plain) {
                lines << label(key.leftJustified(qMax(18, int(key.size()) + 2))) + paint(value, kind);
            });
        return lines.join('\n');
    }
    QString hidden(qsizetype count) const {
        return style("  ⋮  " + QObject::tr("%1 more").arg(count), "\033[2;36m");
    }
    QString result(const QString &text) const { return style(text, "\033[1;32m"); }
    QString stack(int level, const QString &text) const {
        return level == 1 ? result(text) : level == 2 ? label(text) : text;
    }
    QString error(const QString &text) const { return style(text, "\033[31m"); }

    QByteArray prompt(QString format, const QString &session, const Backend &engine, bool fresh,
                      const QString &mode) const {
        if (format.isEmpty()) {
            format = mode + (session.isEmpty() ? ">" : "[{session}]>");
        } else if (mode != "RPN" && !format.contains("{mode}")) {
            format.prepend(mode + " ");
        }
        format.replace("{mode}", mode);
        format.replace("{session}", fresh ? QObject::tr("(fresh)")
                                         : session.isEmpty() ? QObject::tr("(unnamed)") : session);
        if (format.contains('{')) {
            const auto display = engine.display();
            format.replace("{angle}", mode == "FUN" ? "RAD" : engine.angleUnit())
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

static int terminalWidth() {
    winsize size{};
    return ioctl(STDOUT_FILENO, TIOCGWINSZ, &size) == 0 && size.ws_col ? size.ws_col : 80;
}

static void printArray(QTextStream &out, const Palette &colors, const QString &label, const QVariantMap &array) {
    const int rows = array.value("rows").toInt(), columns = array.value("columns").toInt();
    const auto title = array.contains("matrix") ? QObject::tr("Matrix (%1)") : QObject::tr("Vector (%1)");
    out << label << "  " << title.arg(array.value("dimensions").toString()) << '\n';
    constexpr int indent = 7; // Two spaces beyond the stack value column.
    const int width = terminalWidth() - indent;
    const int gutter = QString::number(rows).size();
    QList<int> widths;
    QStringList values;
    for (int c = 1; c <= columns; ++c) widths.append(QString::number(c).size());
    const auto cells = array.value("cells").toList();
    for (const auto &entry : cells) {
        const auto text = entry.toMap().value("display").toString();
        auto &span = widths[values.size() % columns];
        span = qMax(span, ProgramScreen::cells(text));
        values << text;
    }
    for (int start = 0; start < columns;) {
        int end = start, used = gutter;
        while (end < columns && (end == start || used + widths[end] + 2 <= width))
            used += widths[end++] + 2;
        if (start) out << '\n';
        for (int r = 0; r <= rows; ++r) {
            out << QString(indent, ' ') << colors.label((r ? QString::number(r) : QString()).rightJustified(gutter));
            for (int c = start; c < end; ++c) {
                const auto text = r ? values.at((r - 1) * columns + c) : QString::number(c + 1);
                out << QString(2 + widths[c] - ProgramScreen::cells(text), ' ')
                    << (r ? text : colors.label(text));
            }
            out << '\n';
        }
        start = end;
    }
}

// Only the interactive editor assembles physical lines. The engine and
// history both receive the same single command as a one-line submission.
static bool readCommand(QString &line, bool &backspace, const QByteArray &prompt, const QByteArray &more,
                        QTextStream &output, bool &ask, Terminal::Mode &mode) {
    QStringList draft;
    while (true) {
        const bool continuing = !draft.isEmpty();
        if (!CliEditor::read(continuing ? more : prompt, line, continuing, &backspace, mode)) return false;
        if (!continuing && line.isEmpty()) return true;
        if (!continuing && CliEditor::isQuestion(line)) {
            ask = true;
            return true;
        }
        line = line.trimmed();
        if (line.isEmpty()) continue;
        if (continuing) {
            if (line == "/cancel") {
                draft.clear();
                continue;
            }
            if (line == "/back") {
                draft.removeLast();
                continue;
            }
            if (line == "/show") {
                output << draft.join('\n') << Qt::endl;
                continue;
            }
        } else {
            if (Terminal::isSlashCommand(line) || line.startsWith('!')) return true;
        }
        const bool extend = line.endsWith('\\');
        if (extend) line = line.chopped(1).trimmed();
        draft.append(line);
        if (extend) continue;
        line = draft.join(' ').trimmed();
        if (mode != Terminal::Mode::Rpn || !Terminal::incomplete(line)) return true;
    }
}

// Return true only when the stack changed, including an unsaved push.
static bool askSolver(Terminal::Workspace &workspace, const QString &question, const Palette &colors) {
    using namespace Terminal;
    using Status = Workspace::StoryStatus;
    auto &out = workspace.output;
    auto &err = workspace.errors;
    auto proposal = workspace.solveStory(question, true);
    if (proposal.error != Llm::Error::None) {
        err << "llm_model: " << Llm::failure(proposal.error) << Qt::endl;
        return false;
    }
    const bool session = workspace.preferences.value("llm_execution") == "session";
    while (true) {
        const bool correcting = !proposal.correction.isEmpty();
        if (correcting) out << QObject::tr("Original proposal") << Qt::endl;
        out << (correcting ? proposal.correction : proposal.review(colors.bold(QObject::tr("Answer:")))) << Qt::endl;
        if (proposal.outcome != Llm::Outcome::Solved) return false;

        const auto key = correcting ? 'e' : CliEditor::reviewKey(session);
        if (key == '\n') {
            const auto status = workspace.acceptStory(proposal.id);
            if (status == Status::Accepted) return true;
            if (status == Status::SaveFailed) {
                err << QObject::tr("Result added to the stack, but the session could not be saved.") << Qt::endl;
                return true;
            }
            err << (status == Status::Full ? QObject::tr("Stack full") : QObject::tr("Calculation unavailable")) << Qt::endl;
            return false;
        }
        if (key == 'e') {
            QString expression = proposal.tokens.join(' ');
            bool reviewed = false;
            CliEditor::Preview preview;
            if (colors.enabled) {
                preview = [&](const QString &draft) {
                    // Transient edits must not strip metadata from an unchanged submission.
                    auto candidate = proposal;
                    QString diagnostic;
                    const auto status = workspace.editStory(candidate, draft, &diagnostic);
                    const bool valid = status == Status::Reviewed;
                    const auto action = valid ? QObject::tr("Enter  Review") : QObject::tr("Enter  Check");
                    const auto message = valid ? QObject::tr("Answer:") + " " + candidate.result : diagnostic;
                    return CliEditor::Feedback{action + " • Esc  " + QObject::tr("Cancel") + "  " + message, valid};
                };
            } else {
                out << QObject::tr("Enter  Check") << " • Esc  " << QObject::tr("Cancel") << Qt::endl;
            }
            while (CliEditor::readPrivate(expression, CliEditor::PrivatePrompt::Question, preview)) {
                QString diagnostic;
                const auto status = workspace.editStory(proposal, expression, &diagnostic);
                if (status == Status::Stale) {
                    err << QObject::tr("Calculation unavailable") << Qt::endl;
                    return false;
                }
                if (status == Status::Reviewed) {
                    proposal.correction.clear();
                    reviewed = true;
                    break;
                }
                // An unsupported token can contain quoted terminal controls.
                for (auto &c : diagnostic)
                    if (!c.isPrint()) c = '?';
                err << (isatty(fileno(stderr)) ? colors.bold(diagnostic) : diagnostic) << Qt::endl;
            }
            if (reviewed) continue;
        }
        workspace.discardStory();
        if (key != 'd') {
            workspace.llm.clearInspection();
            out << QObject::tr("Cancelled") << Qt::endl;
        }
        return false;
    }
}

static bool help(const Backend &engine, QTextStream &out, QTextStream &errors, const QString &topic) {
    if (topic == "/session") {
        CliSessions::help(out);
        return true;
    }
    if (!topic.isEmpty()) {
        const auto entry = Terminal::lookupHelp(engine, topic);
        if (entry.usage.isEmpty()) {
            errors << QObject::tr("Unknown help topic: %1").arg(topic) << Qt::endl;
            return false;
        }
        out << entry.usage << '\n';
        if (!entry.note.isEmpty()) out << entry.note << '\n';
        if (!entry.example.isEmpty()) out << QObject::tr("Example") << "  " << entry.example << '\n';
        return true;
    }
    out << "omarpn-cli [--fresh | --session NAME] [--mode rpn|alg|fun] [--no-config | --no-startup] [--no-color] [--full]\n"
           "omarpn-cli (--version | -v)\n"
           "omarpn-cli [--full | --json] (--file | -f) PATH [--] [LITERAL ...]\n"
           "omarpn-cli (--export-hp48 | --import-hp48) PATH\n"
           "omarpn-cli --list-sessions [--json] [--no-config]\n"
           "omarpn-cli [--full | --json] --mode alg 'sqrt(3^2+4^2)'\n"
           "omarpn-cli [--full | --json] --mode fun 'Sqrt[3^2+4^2]'\n"
           "omarpn-cli [--full | --json] [--] 12 3 / ...\n"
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
    out << "\n'cube(x)=x^3' define   3 cube   'cube(2)+1' eval\n<< 3 ^ >> 'cube' sto   3 cube   /help cube\n« → a b « a b - » » 'diff' sto   10 4 diff\n<< if dup 0 < then neg end >> 'positive' sto\niferr … then … [else …] end\ncase test then … end [default] end\nstart … next   start … increment step\nfor name … next   for name … increment step   while … repeat … end   do … until … end\n'name' sto   'name' rcl   'name' purg\nstack regs status vars\n/help [command]   /help sqrt   /run PATH   /full [N | stack | regs | vars | results]\n/import (matrix|vector|stats|object|session NAME) PATH\n/export (matrix|vector|stats|object NAME|session) PATH\n/ask QUESTION\n/llm status | usage | models | test | capabilities [test] | inspect [on|off] | retrieval status|build|rebuild|clear|probe|verify|repair|prune|test TEXT\n/config [list | get | set | unset | reset | reload | path | help]\n/session [list | new | use | - | copy | rename | delete | help]\n/results [N | text]   N result\n<< ... >> name sto   ...> /show /back /cancel\n/mode [rpn | alg | fun]\n/history [N] !! !42 !-3 !sin !?sqrt?\n/quit   Ctrl+D\n"
        << "Ctrl+R  " << QObject::tr("Search history backward") << '\n';
    return true;
}

int main(int argc, char **argv) {
    if (printVersionIfRequested(argc, argv, "omarpn-cli")) return 0;
    if (argc > 1 && QByteArrayView(argv[1]).startsWith("--complete-v"))
        return Terminal::shellCompletion(Terminal::ShellClient::Cli, argc, argv);
    QCoreApplication app(argc, argv);
    Backend engine;
    QTextStream input(stdin), output(stdout), errors(stderr);
    auto raw = app.arguments().mid(1);
    if (raw.value(0) == "--keys") {
        if (raw.contains("--mode") && (!raw.contains("--") || raw.indexOf("--mode") < raw.indexOf("--"))) return 1;
        raw.removeOne("--");
        return keySession(engine, raw.mid(1), input, output);
    }
    if (raw.value(0) == "--export-hp48" || raw.value(0) == "--import-hp48") {
        if (raw.value(1) == "--") raw.removeAt(1);
        if (raw.size() != 2) {
            errors << "omarpn-cli " << raw.first() << " PATH" << Qt::endl;
            return 1;
        }
        return translateHp48(raw.last(), raw.first() == "--import-hp48", output, errors);
    }
    Terminal::LaunchOptions options;
    const auto error = options.parse(raw, Terminal::LaunchOptions::Cli);
    if (!error.isEmpty()) {
        errors << error << Qt::endl;
        return 1;
    }
    const auto &args = options.operands;
    const auto &scriptPath = options.scriptPath;
    const bool noConfig = options.noConfig, noStartup = options.noStartup;
    const bool json = options.json, full = options.full, noColor = options.noColor;
    if (options.help)
        return help(engine, output, errors, args.join(' ').simplified()) ? 0 : 1;
    if (options.list) {
        Terminal::Config settings;
        if (!noConfig) settings.load(errors);
        const auto names = CliSessions::names();
        const auto &preferred = settings.session;
        if (json) {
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
    auto &sessionName = options.name;
    auto &fresh = options.fresh;
    const bool terminal = !json && isatty(fileno(stdin)) && isatty(fileno(stdout));
    const bool interactive = terminal && scriptPath.isEmpty() && args.isEmpty();
    if (!sessionName.isEmpty() && (fresh || !interactive)) {
        errors << QObject::tr("Named sessions require an interactive terminal without --fresh.") << Qt::endl;
        return 1;
    }
    Terminal::Config config;
    config.enabled = !noConfig;
    if (interactive && !noConfig) {
        config.load(errors);
        config.apply(engine, sessionName, fresh);
    }
    const auto term = qgetenv("TERM");
    const int launchDepth = config.stackDepth;
    const Palette colors{interactive && config.colorsEnabled(noColor)};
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
        if (!options.notation.isEmpty()) promptLine("[" + options.notation.toUpper() + "] " + message);
        else if (!message.isEmpty()) promptLine(message);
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
        if (interactive || target == "stack") {
            const auto start = selected ? rows.size() - selected
                : target == "stack" ? 0 : qMax<qsizetype>(0, rows.size() - launchDepth);
            if (!selected && start > 0) output << colors.hidden(start) << '\n';
            const auto end = selected ? start + 1 : rows.size();
            const bool inspect = target == "stack";
            const int width = interactive && !stored && !inspect ? terminalWidth() : 0;
            for (auto i = start; i < end; ++i) {
                const auto level = rows.size() - i;
                const QString label = level == 1 ? "X 1" : level == 2 ? "Y 2"
                    : QString::number(level).rightJustified(3);
                const auto heading = colors.stack(level, label);
                auto value = rows[i];
                if (interactive && !stored && value.startsWith('[') &&
                    (inspect || ProgramScreen::cells(value) + 5 > width)) {
                    const auto fields = engine.inspectLevel(level);
                    if (fields.contains("cells")) {
                        if (inspect) {
                            printArray(output, colors, heading, fields);
                            continue;
                        }
                        const auto size = fields.value("dimensions").toString();
                        value = fields.contains("matrix") ? "[[" + size + "]]" : "[" + size + " …]";
                    }
                }
                output << heading << "  " << colors.stack(level, value) << '\n';
            }
        } else {
            output << rows.last() << Qt::endl;
        }
    };
    auto handle = [&](const Terminal::Evaluation &result) {
        report = result.report;
        if (result.ok()) return true;
        if (!result.token.isEmpty()) {
            screen.reset();
            if (json) snapshot();
            if (json && result.path.isEmpty()) return false;
        }
        if (!result.path.isEmpty()) {
            errors << result.path << ':';
            if (!result.line) {
                errors << ' ' << result.error << Qt::endl;
                return false;
            }
            errors << result.line << ": ";
        }
        errors << diagnostics.error(result.token.isEmpty() ? result.error : result.token + ": " + result.error) << Qt::endl;
        return false;
    };
    auto evaluateBatch = [&](const QString &line) {
        const auto mode = options.mode.value_or(EntryMode::Rpn);
        if (mode == EntryMode::Rpn) return Terminal::evaluate(engine, line);
        Terminal::Evaluation result;
        result.token = line.isEmpty() ? "--mode " + Terminal::entryModes.key(mode) : line;
        result.error = engine.expression(line, nullptr, mode == EntryMode::Functional
            ? Backend::Syntax::Functional : Backend::Syntax::Algebraic);
        return result;
    };
    if (!scriptPath.isEmpty()) {
        // Parse each shell argument as one object, never as a command line.
        for (qsizetype i = 0; i < args.size(); ++i) {
            engine.press("paste", args.at(i));
            if (!engine.error().isEmpty()) {
                errors << scriptPath << ": " << QObject::tr("Argument %1").arg(i + 1)
                       << ": " << engine.error() << Qt::endl;
                if (json) snapshot();
                return 1;
            }
        }
        if (!handle(Terminal::runScript(engine, scriptPath))) return 1;
    } else if (!args.isEmpty()) {
        if (!handle(evaluateBatch(args.join(' ')))) return 1;
    } else if (!interactive) {
        QString line;
        while (input.readLineInto(&line)) {
            line = line.trimmed();
            if (!line.isEmpty() && !handle(evaluateBatch(line))) return 1;
        }
    } else {
        Terminal::Workspace workspace(engine, config, output, errors, !noConfig && !noStartup, full);
        if (options.mode) workspace.mode = *options.mode;
        auto &sessions = workspace.sessions;
        const auto &commands = sessions.history();
        if (!sessions.start(sessionName, fresh, [&](const QString &message, QString &answer) {
                output << message << Qt::endl;
                return CliEditor::readResponse(answer, -1, false);
            })) return 1;
        handle(workspace.startup(engine));
        attachProgramIO();
        sessions.persist();
        print(report, full);
        CliEditor::setup(engine, fresh, colors.enabled && config.highlight,
                         colors.confirmationPrompt().toUtf8(), colors.confirmationPrompt(true).toUtf8());
        sessions.onAppend = CliEditor::remember;
        sessions.onReset = [](const History &history) {
            CliEditor::resetHistory(history.limit, history.lines);
        };
        sessions.onReset(commands);
        workspace.confirm = [&](const QString &message) {
            output << message << '\n' << colors.confirmationPrompt() << Qt::flush;
            QString answer;
            return CliEditor::read({}, answer) && QStringList{"y", "yes"}.contains(answer.trimmed().toLower());
        };
        workspace.confirmModel = [](const QString &message) { return CliEditor::confirmModel(message); };
        workspace.llm.confirmProvider = [&](const Terminal::Llm::QuestionDestination &target) {
            using Terminal::Llm::Approval;
            bool remember = false;
            if (!CliEditor::confirmModel(colors.questionPrompt(target), &remember)) return Approval::Decline;
            return remember ? Approval::Always : Approval::Session;
        };
        workspace.waitForModel = [&](Terminal::Llm::Client &client) {
            if (!client.diagnosticStep().isEmpty()) output << client.diagnosticStep() << Qt::endl;
            waitForModel(client);
        };
        workspace.formatTestResult = [&](const QString &text) {
            return text == Terminal::solverTestAnswer ? colors.result(text) : colors.error(text);
        };
        workspace.formatAskStatus = [&](const QString &text) { return colors.checklist(text); };
        workspace.llm.progress = [&](const QString &message) { output << message << Qt::endl; };
        workspace.storyProgress = [&](int call, int limit) {
            output << QObject::tr("Solver request %1 of up to %2. Ctrl+C or Esc cancels.").arg(call).arg(limit) << Qt::endl;
        };
        workspace.clarifyStory = [&](const QString &prompt, const QString &question) -> std::optional<QString> {
            output << prompt << "\n\n" << QObject::tr("Enter  Submit") << " • Esc  " << QObject::tr("Cancel") << Qt::endl;
            QString answer = question;
            if (!CliEditor::readPrivate(answer, CliEditor::PrivatePrompt::Question)) return {};
            return answer;
        };
        sessions.confirmDelete = [&](const QString &name) {
            return workspace.confirm(QObject::tr("Delete session '%1' and all its history?").arg(name));
        };
        workspace.onExpansion = [&](const QString &line) { output << line << Qt::endl; };
        QString line;
        while (true) {
            output.flush();
            const auto prompt = colors.prompt(workspace.launch.prompt, sessions.name(), engine, fresh,
                                              workspace.modeLabel());
            auto draftMode = workspace.mode;
            CliEditor::setRecall([&](int offset, Terminal::Mode &mode) {
                draftMode = offset < 0 ? workspace.mode : workspace.historyMode(commands.lines.size() - 1 - offset, workspace.mode);
                mode = draftMode;
                return colors.prompt(workspace.launch.prompt, sessions.name(), engine, fresh,
                                     Terminal::entryModes.key(mode).toUpper());
            });
            bool backspace = false;
            bool ask = false;
            const bool read = readCommand(line, backspace, prompt, colors.styledPrompt("...>"), output, ask, draftMode);
            CliEditor::setRecall({});
            if (!read) break;
            if (ask) {
                if (line.trimmed().startsWith("/llm")) {
                    workspace.submit(line);
                    continue;
                }
                output << colors.error(QObject::tr("AI MAY MAKE MISTAKES - CHECK RESULTS")) << Qt::endl;
                if (const auto blocker = workspace.askBlocker(); !blocker.isEmpty()) {
                    errors << diagnostics.checklist(blocker) << Qt::endl;
                    continue;
                }
                if (!workspace.askConfigured()) {
                    while (!workspace.askConfigured()) {
                        QStringList completed;
                        const auto setup = workspace.askSetup(&completed);
                        output << colors.checklist(setup, completed) << '\n';
                        output << "Esc " << QObject::tr("Cancel") << Qt::endl;
                        QString command;
                        if (!CliEditor::readPrivate(command, CliEditor::PrivatePrompt::Setup)) break;
                        output << workspace.configureAsk(command) << Qt::endl;
                    }
                    if (workspace.askConfigured()) output << QObject::tr("Setup complete. Run /ask again.") << Qt::endl;
                    continue;
                }
                const auto question = line.trimmed().mid(4).trimmed();
                if (question.isEmpty() || engine.editing()) {
                    errors << "/ask QUESTION" << Qt::endl;
                    continue;
                }
                if (askSolver(workspace, question, colors)) print({}, full);
                continue;
            }
            screen.reset();
            const auto reply = line.isEmpty()
                ? workspace.idle(backspace ? Terminal::IdleKey::Backspace : Terminal::IdleKey::Enter)
                : workspace.submit(line, draftMode);
            handle(reply.evaluation);
            if (reply.action == Terminal::Action::Quit) break;
            if (reply.action == Terminal::Action::Display) print(report, reply.stored, reply.level);
            if (reply.action == Terminal::Action::Help) help(engine, output, errors, reply.topic);
            if (reply.action == Terminal::Action::Results) {
                for (const auto &row : reply.results)
                    output << colors.label(QString::number(row.number).rightJustified(5)) << "  "
                           << row.expression << "  →  " << colors.result(row.value) << '\n';
                if (reply.results.isEmpty()) output << QObject::tr("No matching results") << '\n';
            }
            if (reply.action == Terminal::Action::History) {
                for (int i = reply.historyStart; i < commands.lines.size(); ++i)
                    output << colors.label(QString::number(commands.first + i).rightJustified(5)) << "  " << commands.lines[i] << '\n';
            }
        }
        if (!sessions.finish([&](const QString &message, QString &answer) {
                // Esc, Ctrl+D and Ctrl+G cancel a libedit response. A live
                // terminal still needs an explicit discard decision.
                pollfd input{STDIN_FILENO, POLLIN, 0};
                do {
                    output << message << Qt::endl;
                    if (CliEditor::readResponse(answer, -1, false)) return true;
                } while (isatty(STDIN_FILENO) && poll(&input, 1, 0) >= 0 &&
                         !(input.revents & (POLLHUP | POLLERR | POLLNVAL)));
                return false;
            })) return 1;
    }
    if (json) snapshot();
    else if (!interactive) print(report, full);
    return 0;
}
