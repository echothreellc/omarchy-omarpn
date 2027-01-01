#include "shellcompletion.h"
#include "version.h"
#include "launchoptions.h"
#include "terminal.h"
#include "translator.h"
#include "tuiworkspace.h"
#include "tuiprogram.h"
#include <QCoreApplication>
#include <clocale>
#include <unistd.h>

namespace {
const char usage[] = "omarpn-tui [--fresh | --session NAME] [--mode rpn|alg|fun] [--no-config | --no-startup] [--no-color] [--full]\n"
                     "omarpn-tui (--version | -v)";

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

int run(Terminal::LaunchOptions options, Translator &translator, QString &failure) {
    const auto term = qgetenv("TERM");
    failure = QObject::tr("An interactive terminal is required. Use omarpn-cli for batch input.");
    if (!isatty(STDIN_FILENO) || !isatty(STDOUT_FILENO) || term.isEmpty() || term == "dumb") return 1;

    Terminal::Config config;
    config.enabled = !options.noConfig;
    QString messages;
    QTextStream output(&messages);
    if (!options.noConfig) config.load(output);
    Tui::Screen screen;
    if (!screen.open(config.colorsEnabled(options.noColor), config.highlight)) return 1;

    Backend engine;
    if (!options.noConfig) config.apply(engine, options.name, options.fresh);
    Terminal::Workspace workspace(engine, config, output, output, !options.noConfig && !options.noStartup, options.full);
    if (options.mode) workspace.mode = *options.mode;
    auto &sessions = workspace.sessions;
    if (!sessions.start(options.name, options.fresh, [&](const QString &message, QString &answer) {
            output.flush();
            failure = messages.trimmed();
            const bool accepted = screen.ask(failure + "  " + message, answer);
            screen.repaint();
            return accepted;
        })) return 1;
    failure = QObject::tr("Terminal I/O failed.");
    workspace.confirm = [&](const QString &message) { return screen.confirm(message); };
    workspace.confirmModel = [&](const QString &message) { return screen.confirmModel(message); };
    workspace.llm.confirmProvider = [&](const Terminal::Llm::QuestionDestination &target) {
        return Tui::confirmProvider(screen, target);
    };
    workspace.llm.progress = [&](const QString &message) { screen.program({}, message, nullptr, false); };
    workspace.waitForModel = [&](Terminal::Llm::Client &client) {
        if (!client.diagnosticStep().isEmpty())
            return Tui::waitForReply(screen, client, client.diagnosticStep());
        while (client.busy()) {
            QCoreApplication::processEvents();
            if (!client.busy()) break;
            const auto key = screen.next(25).key;
            if (key == Tui::Key::Interrupt || key == Tui::Key::Escape ||
                key == Tui::Key::Close || key == Tui::Key::Error || key == Tui::Key::Quit) break;
        }
    };
    sessions.confirmDelete = [&](const QString &name) {
        return screen.confirm(QObject::tr("Delete session '%1' and all its history?").arg(name));
    };
    const auto result = workspace.startup(engine);
    if (!result.ok()) output << diagnostic(result);
    sessions.persist();

    Tui::Program program(engine, screen);
    Tui::Workspace app(engine, workspace, options.full, options.fresh, config, program);
    output.flush();
    app.view.message = messages.simplified();
    bool redraw = true;
    QObject::connect(&translator, &Translator::changed, &engine, [&] {
        app.refresh();
        screen.repaint();
        redraw = true;
    });
    while (true) {
        QCoreApplication::processEvents();
        if (redraw && !screen.draw(app.view, app.draft, engine)) return 1;
        redraw = false;
        auto event = program.next();
        if (event.key == Tui::Key::Interrupt) event.key = Tui::Key::Cancel;
        using Tui::Key;
        if (event.key == Key::Error) return 1;
        if (event.key == Key::Close) return sessions.persist() ? 0 : 1;
        if (event.key == Key::Idle) {
            // A live language change can request a repaint while next() polls.
            if (!screen.small() && app.paletteReady()) redraw = true;
            continue;
        }
        redraw = true;
        if (event.key == Key::Redraw) continue;
        if (screen.small()) {
            if (app.view.source || app.view.grid) continue;
            if (event.key == Key::Quit && app.draft.text.empty()) break;
            if (event.key != Key::Cancel) continue;
            app.view.search.reset();
            app.view.menu = {};
            app.view.report.clear();
            app.view.scroll = 0;
        }
        if (!app.input(event, screen, output, messages)) break;
        app.privateInput(screen);
    }
    if (sessions.finish([&](const QString &message, QString &answer) {
            output.flush();
            return screen.ask(message + "  " + messages.simplified(), answer, false);
        })) return 0;
    failure = messages.trimmed();
    return 1;
}
}

int main(int argc, char **argv) {
    if (printVersionIfRequested(argc, argv, "omarpn-tui")) return 0;
    if (argc > 1 && QByteArrayView(argv[1]).startsWith("--complete-v"))
        return Terminal::shellCompletion(Terminal::ShellClient::Tui, argc, argv);
    QCoreApplication app(argc, argv);
    std::setlocale(LC_CTYPE, "");
    Translator translator;
    app.installTranslator(&translator);
    Terminal::LaunchOptions options;
    const auto error = options.parse(app.arguments().mid(1), Terminal::LaunchOptions::Tui);
    if (!error.isEmpty()) {
        QTextStream(stderr) << error << '\n' << usage << '\n' << "omarpn-cli --help" << Qt::endl;
        return 1;
    }
    if (options.help) {
        QTextStream(stdout) << usage << Qt::endl;
        return 0;
    }
    // Print diagnostics only after the screen has restored the shell.
    QString failure;
    int status = run(options, translator, failure);
    if (status) QTextStream(stderr) << failure << Qt::endl;
    return status;
}
