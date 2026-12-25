#include "terminal.h"
#include "translator.h"
#include "tuiworkspace.h"
#include "tuiprogram.h"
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

    Tui::Program program(engine, screen);
    Tui::Workspace app(engine, workspace, options.full, options.fresh);
    output.flush();
    app.view.message = messages.simplified();
    bool redraw = true;
    QObject::connect(&translator, &Translator::changed, &engine, [&] {
        app.refresh();
        redraw = true;
    });
    while (true) {
        QCoreApplication::processEvents();
        if (redraw && !screen.draw(app.view, app.draft)) return 1;
        auto event = program.next();
        if (event.key == Tui::Key::Interrupt) event.key = Tui::Key::Cancel;
        using Tui::Key;
        if (event.key == Key::Error) return 1;
        if (event.key == Key::Close) break;
        redraw = event.key != Key::Idle;
        if (!redraw || event.key == Key::Redraw) continue;
        if (screen.small() && event.key != Key::Cancel && event.key != Key::Quit) continue;
        if (!app.input(event, screen.pageSize(), output, messages)) break;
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
