#pragma once

#include <QString>
#include <string>

struct screen;

namespace Tui {
enum class Key {
    Idle, Redraw, Close, Quit, Error, Enter, Cancel, Left, Right, Home, End, Backspace, Delete, Text
};

struct Event {
    Key key;
    wchar_t character = 0;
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
    bool draw(const QString &session, const QString &value, const QString &message,
              const std::wstring &draft, size_t cursor);

private:
    screen *terminal = nullptr;
    bool pasteSupported = false;
    bool pasting = false;
    bool resize();
    void pasteMode(bool enabled);
};
}
