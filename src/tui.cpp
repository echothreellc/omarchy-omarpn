#include "terminal.h"
#include "translator.h"
#include "tuiscreen.h"
#include <QCoreApplication>
#include <clocale>
#include <unistd.h>

namespace {
const char usage[] = "omarpn-tui [--fresh | --session NAME] [--no-config | --no-startup] [--no-color] [--full]";

struct Options {
    bool fresh = false, noConfig = false, noStartup = false, noColor = false, full = false;
    QString name;

    bool parse(QStringList args) {
        fresh = args.removeAll("--fresh");
        noConfig = args.removeAll("--no-config");
        noStartup = args.removeAll("--no-startup");
        noColor = args.removeAll("--no-color");
        full = args.removeAll("--full");
        if (args.isEmpty()) return true;
        if (fresh || args.size() != 2 || args.first() != "--session") return false;
        name = args.last();
        return CliSessions::validName(name);
    }
};

QString diagnostic(const Terminal::Evaluation &result) {
    QString text;
    if (!result.path.isEmpty()) {
        text = result.path;
        if (result.line) text += ":" + QString::number(result.line);
        text += ": ";
    }
    if (!result.token.isEmpty()) text += result.token + ": ";
    return text + result.error;
}

int run(Options options, Translator &translator, QString &failure) {
    const auto term = qgetenv("TERM");
    failure = QObject::tr("An interactive terminal is required. Use omarpn-cli for batch input.");
    if (!isatty(STDIN_FILENO) || !isatty(STDOUT_FILENO) || term.isEmpty() || term == "dumb") return 1;

    Terminal::Config config;
    QString messages;
    QTextStream output(&messages);
    if (!options.noConfig) config.load(output);
    Tui::Screen screen;
    if (!screen.open(config.colorsEnabled(options.noColor))) return 1;

    failure = QObject::tr("Terminal I/O failed.");
    Backend engine;
    if (!options.noConfig) config.apply(engine, options.name, options.fresh);
    Terminal::Workspace workspace(engine, config, output, output, !options.noConfig && !options.noStartup, options.full);
    auto &sessions = workspace.sessions;
    if (!options.fresh && !sessions.open(options.name)) {
        failure = messages.trimmed();
        return 1;
    }
    // Destructive session dialogs belong to the session browser.
    sessions.confirmDelete = [&](const QString &) {
        output << QObject::tr("Use omarpn-cli for this view.");
        return false;
    };
    const auto result = workspace.startup(engine);
    if (!result.ok()) output << diagnostic(result);
    sessions.persist();

    std::wstring draft;
    size_t cursor = 0;
    bool redraw = true;
    QObject::connect(&translator, &Translator::changed, &engine, [&] { redraw = true; });
    bool running = true;
    while (running) {
        QCoreApplication::processEvents();
        if (redraw) {
            const auto label = options.fresh ? QObject::tr("(fresh)") :
                sessions.name().isEmpty() ? QObject::tr("(unnamed)") : sessions.name();
            const auto values = engine.rows(options.full);
            const auto x = values.isEmpty() ? QObject::tr("Empty stack") : values.last();
            output.flush();
            if (!screen.draw(label, x, messages.simplified(), draft, cursor)) return 1;
            redraw = false;
        }
        const auto event = screen.next();
        using Tui::Key;
        if (event.key == Key::Error) return 1;
        if (event.key == Key::Close || (event.key == Key::Quit && draft.empty())) break;
        if (event.key == Key::Idle) continue;
        redraw = true;
        if (event.key == Key::Cancel) {
            draft.clear();
            cursor = 0;
        }
        if (screen.small()) continue;
        switch (event.key) {
        case Key::Text: draft.insert(cursor++, 1, event.character); break;
        case Key::Left: if (cursor) --cursor; break;
        case Key::Right: if (cursor < draft.size()) ++cursor; break;
        case Key::Home: cursor = 0; break;
        case Key::End: cursor = draft.size(); break;
        case Key::Backspace: if (cursor) draft.erase(--cursor, 1); break;
        case Key::Delete: if (cursor < draft.size()) draft.erase(cursor, 1); break;
        case Key::Enter: {
            const auto line = QString::fromStdWString(draft).trimmed();
            draft.clear();
            cursor = 0;
            if (line.isEmpty()) break;
            output.seek(0);
            messages.clear();
            const auto reply = workspace.submit(line);
            using Terminal::Action;
            if (reply.action == Action::Quit) running = false;
            if (!reply.evaluation.ok()) output << diagnostic(reply.evaluation);
            else if (reply.action == Action::Help) {
                const auto help = Terminal::lookupHelp(engine, reply.topic);
                output << (help.usage.isEmpty() ? QObject::tr("Use omarpn-cli for this view.") : help.usage);
            } else if (reply.action == Action::Results) {
                for (const auto &row : reply.results) output << row.expression << " = " << row.value << '\n';
            } else if (reply.action == Action::History) {
                const auto &history = sessions.history().lines;
                for (int i = reply.historyStart; i < history.size(); ++i) output << history[i] << '\n';
            } else if (reply.level) {
                const auto rows = engine.rows(true);
                if (!rows.isEmpty()) output << rows.at(rows.size() - reply.level);
            } else if (!reply.evaluation.report.isEmpty()) {
                output << QObject::tr("Use omarpn-cli for this view.");
            }
            break;
        }
        default: break;
        }
    }
    if (sessions.persist()) return 0;
    failure = messages.trimmed();
    return 1;
}
}

int main(int argc, char **argv) {
    QCoreApplication app(argc, argv);
    std::setlocale(LC_CTYPE, "");
    Translator translator;
    app.installTranslator(&translator);
    auto args = app.arguments().mid(1);
    if (args == QStringList{"--help"} || args == QStringList{"-h"}) {
        QTextStream(stdout) << usage << Qt::endl;
        return 0;
    }
    Options options;
    if (!options.parse(args)) {
        QTextStream(stderr) << usage << '\n' << "omarpn-cli --help" << Qt::endl;
        return 1;
    }
    // Print diagnostics only after the screen has restored the shell.
    QString failure;
    int status = run(options, translator, failure);
    if (status) QTextStream(stderr) << failure << Qt::endl;
    return status;
}
