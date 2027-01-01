#include "tuiprogram.h"
#include "terminalinput.h"
#include <QCoreApplication>
#include <QElapsedTimer>

namespace Tui {
Program::Program(Backend &engine, Screen &screen) : engine(engine), screen(screen) {
    attach(engine);
}

// The copy has its own LCD and callbacks but shares the terminal event
// queue, including typeahead and close notifications, with the live run.
void Program::attach(Backend &target) {
    target.setProgramWait([this, &target](int timeout) { return wait(target, timeout); });
    target.setProgramPrompt([this, &target](const QString &message, QString *answer, const Backend::InputOptions &options) {
        return prompt(target, message, answer, options);
    });
}

Program::~Program() {
    engine.setProgramWait({});
    engine.setProgramPrompt({});
}

Event Program::read(int timeout) {
    QCoreApplication::processEvents();
    const auto event = screen.next(timeout);
    if (event.key == Key::Close || event.key == Key::Error) closed = event.key;
    return event;
}

bool Program::cancelled(Key key) const {
    return closed != Key::Idle || key == Key::Quit || key == Key::Escape || key == Key::Interrupt;
}

int Program::wait(Backend &target, int timeout) {
    QElapsedTimer timer;
    timer.start();
    bool repaint = timeout != 0;
    while (true) {
        if (repaint && !screen.program(target.programDisplay(), &target == &engine ? QString() : QObject::tr("Run copy"), nullptr, false)) {
            closed = Key::Error;
            return -1;
        }
        repaint = false;
        const int remaining = timeout > 0 ? qMax<qint64>(0, timeout - timer.elapsed()) : 0;
        if (timeout > 0 && !remaining) return 0;
        const auto event = timeout <= 0 && !queued.isEmpty() ? queued.takeFirst()
            : read(timeout < 0 ? 75 : qMin(75, remaining));
        if (cancelled(event.key)) return -1;
        if (event.key == Key::Redraw) {
            repaint = timeout != 0;
            continue;
        }
        if (event.key == Key::Idle) {
            if (!timeout) return 0;
            continue;
        }
        if (timeout > 0) {
            queued.append(event);
            continue;
        }
        if (screen.small()) {
            if (!timeout) return 0;
            continue;
        }
        if (event.key == Key::Enter) return Terminal::keyCode('\r');
        if (event.key == Key::Backspace) return Terminal::keyCode(127);
        if (event.key == Key::Text && event.character <= 127) {
            const int code = Terminal::keyCode(event.character);
            if (code) return code;
        }
        if (!timeout) return 0;
    }
}

bool Program::prompt(Backend &target, const QString &message, QString *answer, const Backend::InputOptions &options) {
    Draft response;
    if (answer) {
        response.set(*answer);
        if (options.cursor >= 0) response.cursor = qMin(size_t(options.cursor), response.text.size());
    }
    auto label = options.retry ? QObject::tr("Invalid syntax") + "  " + message : message;
    if (!options.notation.isEmpty()) label.prepend("[" + options.notation.toUpper() + "] ");
    if (&target != &engine) label.prepend(QObject::tr("Run copy") + "  ·  ");
    if (!answer) label += "  " + QObject::tr("Press Enter to continue");
    bool redraw = true;
    while (true) {
        if (redraw && !screen.program(target.programDisplay(), label, answer ? &response : nullptr, options.overwrite)) {
            closed = Key::Error;
            return false;
        }
        auto event = queued.isEmpty() ? read(75) : queued.takeFirst();
        if (cancelled(event.key)) return false;
        redraw = event.key != Key::Idle;
        if (screen.small()) continue;
        if (event.key == Key::Enter) {
            if (answer) *answer = QString::fromStdWString(response.text);
            return true;
        }
        if (event.key == Key::Paste)
            for (auto &c : event.paste) if (c == L'\n') c = L' ';
        if (answer) response.edit(event, options.overwrite);
    }
}
}
