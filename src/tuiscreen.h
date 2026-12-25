#pragma once

#include "backend.h"
#include "tuimenu.h"
#include "tuieditor.h"

struct screen;

namespace Tui {
struct View {
    Menu menu;
    QStringList candidates;
    int candidate = 0;
    QString session, modes, wordSize, message;
    QStringList stack, memory, results;
    QStringList report, frozen;
    int mask = 0;
    int scroll = 0;
    bool hideMemory = false;
};

// The executable owns one terminal for its lifetime. All curses and signal
// handling stays here, including while the process is stopped by the shell.
class Screen {
public:
    Screen() = default;
    Screen(const Screen &) = delete;
    Screen &operator=(const Screen &) = delete;
    ~Screen();

    bool open(bool color, bool highlight);
    Event next(int timeout = 75);
    bool program(const Backend::ProgramDisplay &lcd, const QString &prompt,
                 const Draft *answer, bool overwrite);
    bool small() const;
    bool draw(View &view, const Draft &draft, const Backend &engine);
    int pageSize() const;
    int draftWidth() const;
    void repaint();
    bool ask(const QString &message, QString &answer);
    bool confirm(const QString &message);

private:
    screen *terminal = nullptr;
    bool highlightInput = false;
    bool pasteSupported = false;
    bool pasting = false;
    std::wstring pasted;
    bool resize();
    void pasteMode(bool enabled);
};
}
