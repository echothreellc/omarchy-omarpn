#include "tuieditor.h"
#include <cwchar>
#include <cwctype>

namespace Tui {
void Draft::set(const QString &line) {
    text = line.toStdWString();
    for (auto &c : text)
        if (!c || wcwidth(c) < 0) c = L' ';
    moveTo(text.size());
    undo.clear();
    redo.clear();
}

void Draft::moveTo(size_t position, bool extend) {
    if (!extend) anchor = text.npos;
    else if (anchor == text.npos) anchor = cursor;
    cursor = std::min(position, text.size());
}

void Draft::replace(size_t begin, size_t end, const std::wstring &value) {
    if (begin == end && value.empty()) return;
    if (undo.size() == 100) undo.pop_front();
    undo.push_back(*this);
    redo.clear();
    text.replace(begin, end - begin, value);
    moveTo(begin + value.size());
}

void Draft::restore(History &from, History &to) {
    if (from.empty()) return;
    to.push_back(*this);
    static_cast<Selection &>(*this) = std::move(from.back());
    from.pop_back();
}

void Draft::edit(Event event, bool overwrite) {
    size_t begin = first(), end = last();
    const bool selected = begin != end;
    const auto previousWord = [&] {
        size_t i = cursor;
        while (i && iswspace(text[i - 1])) --i;
        while (i && !iswspace(text[i - 1])) --i;
        return i;
    };
    const auto home = [&] { return cursor ? text.rfind(L'\n', cursor - 1) + 1 : size_t(0); };
    const auto limit = [&] { return std::min(text.find(L'\n', cursor), text.size()); };
    switch (event.key) {
    case Key::Text:
        if (overwrite && !selected && end < text.size()) ++end;
        return replace(begin, end, std::wstring(1, event.character));
    case Key::Left: return moveTo(selected ? begin : cursor ? cursor - 1 : 0);
    case Key::Right: return moveTo(selected ? end : cursor + 1);
    case Key::SelectLeft: return moveTo(cursor ? cursor - 1 : 0, true);
    case Key::SelectRight: return moveTo(cursor + 1, true);
    case Key::Home: return moveTo(home());
    case Key::End: return moveTo(limit());
    case Key::WordLeft: return moveTo(previousWord());
    case Key::WordRight:
        while (end < text.size() && !iswspace(text[end])) ++end;
        while (end < text.size() && iswspace(text[end])) ++end;
        return moveTo(end);
    case Key::Backspace:
        if (!selected && begin) --begin;
        return replace(begin, end, {});
    case Key::Delete:
        if (!selected && end < text.size()) ++end;
        return replace(begin, end, {});
    case Key::CutWord: case Key::CutStart: case Key::CutEnd:
        if (!selected) {
            if (event.key == Key::CutWord) begin = previousWord();
            else if (event.key == Key::CutStart) begin = home();
            else end = limit();
        }
        if (end > begin) cut = text.substr(begin, end - begin);
        return replace(begin, end, {});
    case Key::Yank: if (!cut.empty()) replace(begin, end, cut); return;
    case Key::UndoEdit: return restore(undo, redo);
    case Key::RedoEdit: return restore(redo, undo);
    case Key::Cancel: return replace(0, text.size(), {});
    default: return;
    }
}
}
