#pragma once

#include <QStringList>
#include <string>

struct screen;

namespace Tui {
enum class Key {
    Idle, Redraw, Close, Quit, Error, Enter, Cancel, Left, Right, Home, End, Backspace, Delete, Text,
    Up, Down, PageUp, PageDown, Escape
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
    QString session, modes, wordSize, message;
    QStringList stack, memory, results;
    QStringList report;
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
    Event next();
    bool small() const;
    bool draw(View &view, const Draft &draft);
    int pageSize() const;

private:
    screen *terminal = nullptr;
    bool pasteSupported = false;
    bool pasting = false;
    bool resize();
    void pasteMode(bool enabled);
};
}
