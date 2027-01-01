#pragma once

#include "notation.h"
#include <optional>
#include <QString>
#include <deque>
#include <string>
#include <vector>

namespace Tui {
enum class Key {
    Idle, Redraw, WheelUp, WheelDown, Close, Quit, Error, Enter, Cancel, Left, Right, Home, End, Backspace, Delete, Text,
    Up, Down, PageUp, PageDown, Escape, Interrupt, Help, Actions, Tab, BackTab,
    WordLeft, WordRight, SelectLeft, SelectRight, CutStart, CutEnd, CutWord, Yank, UndoEdit, RedoEdit,
    Debug, Breakpoint, Panel, Inspect, Previous, Next, Newline, Paste, Search, External, CopyExpression
};

struct Event {
    Key key;
    wchar_t character = 0;
    std::wstring paste = {};
};

// Positions are Unicode character offsets on Linux. No styles or terminal
// escape sequences belong in the edit history.
struct Selection {
    std::wstring text;
    std::optional<Terminal::Mode> recalled;
    size_t cursor = 0;
    size_t anchor = std::wstring::npos;
    size_t first() const { return std::min(cursor, anchor); }
    size_t last() const { return anchor == text.npos ? cursor : std::max(cursor, anchor); }
};

struct Layout {
    struct Row { size_t begin, end; int line; };
    std::vector<Row> rows;
    int current = 0;
    int column = 0;
};

class Draft : public Selection {
public:
    void set(const QString &line);
    Layout layout(int width) const;
    bool vertical(int width, int step);
    void edit(const Event &event, bool overwrite = false);
    void replace(size_t begin, size_t end, const std::wstring &value);
    void moveTo(size_t position, bool extend = false);

private:
    using History = std::deque<Selection>;
    History undo, redo;
    int goal = -1;
    std::wstring cut;
    void restore(History &from, History &to);
};
}
