#pragma once
#include "tuiscreen.h"

namespace Tui {
// Installed after startup. Program replies never pass through Workspace::submit.
class Program {
public:
    Program(Backend &engine, Screen &screen);
    ~Program();
    void attach(Backend &target);
    Event next() {
        if (closed != Key::Idle) return {closed};
        return queued.isEmpty() ? screen.next() : queued.takeFirst();
    }

private:
    Backend &engine;
    Screen &screen;
    Key closed = Key::Idle;
    // A timed wait services resize and cancellation without swallowing typeahead.
    QList<Event> queued;
    Event read(int timeout);
    bool cancelled(Key key) const;
    int wait(Backend &target, int timeout);
    bool prompt(Backend &target, const QString &message, QString *answer, const Backend::InputOptions &options);
};
}
