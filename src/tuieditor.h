#pragma once

#include <QString>
#include <deque>
#include <string>

namespace Tui {
enum class Key {
    Idle, Redraw, Close, Quit, Error, Enter, Cancel, Left, Right, Home, End, Backspace, Delete, Text,
    Up, Down, PageUp, PageDown, Escape, Interrupt, Help, Actions, Tab,
    WordLeft, WordRight, SelectLeft, SelectRight, CutStart, CutEnd, CutWord, Yank, UndoEdit, RedoEdit
};

struct Event {
    Key key;
    wchar_t character = 0;
};

// Positions are Unicode character offsets on Linux. No styles or terminal
// escape sequences belong in the edit history.
struct Selection {
    std::wstring text;
    size_t cursor = 0;
    size_t anchor = std::wstring::npos;
    size_t first() const { return std::min(cursor, anchor); }
    size_t last() const { return anchor == text.npos ? cursor : std::max(cursor, anchor); }
};

class Draft : public Selection {
public:
    void set(const QString &line);
    void edit(Event event, bool overwrite = false);
    void replace(size_t begin, size_t end, const std::wstring &value);
    void moveTo(size_t position, bool extend = false);

private:
    using History = std::deque<Selection>;
    History undo, redo;
    std::wstring cut;
    void restore(History &from, History &to);
};
}
