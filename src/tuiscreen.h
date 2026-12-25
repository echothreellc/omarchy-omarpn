#pragma once

#include "backend.h"
#include "tuimenu.h"
#include <string>

struct screen;

namespace Tui {
enum class Key {
    Idle, Redraw, Close, Quit, Error, Enter, Cancel, Left, Right, Home, End, Backspace, Delete, Text,
    Up, Down, PageUp, PageDown, Escape, Interrupt, Help, Actions, Tab
};

struct Event {
    Key key;
    wchar_t character = 0;
};

struct Draft {
    std::wstring text;
    size_t cursor = 0;
    void set(const QString &line);
    void edit(Event event, bool overwrite = false);
};

struct View {
    Menu menu;
    QString session, modes, wordSize, message;
    QStringList stack, memory, results;
    QStringList report, frozen;
    int mask = 0;
    int scroll = 0;
    int continuation = 0;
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

    bool open(bool color);
    Event next(int timeout = 75);
    bool program(const Backend::ProgramDisplay &lcd, const QString &prompt,
                 const Draft *answer, bool overwrite);
    bool small() const;
    bool draw(View &view, const Draft &draft);
    int pageSize() const;
    void repaint();
    bool ask(const QString &message, QString &answer);
    bool confirm(const QString &message);

private:
    screen *terminal = nullptr;
    bool pasteSupported = false;
    bool pasting = false;
    bool resize();
    void pasteMode(bool enabled);
};
}
