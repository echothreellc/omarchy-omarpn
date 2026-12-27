#include "tuiscreen.h"
#include <algorithm>
#include <cwctype>
#include <curses.h>

namespace Tui {
void Screen::nativeSelection() {
    native = true;
    track(false);
}

void Screen::track(bool enable, bool onlyWheel) {
    enable = enable && !native && !clipboard.isEmpty();
    if (wheelOnly != onlyWheel) pointer = {};
    wheelOnly = onlyWheel;
    if (enable == tracking) return;
    pointer = {};
    if (enable) {
        const mmask_t mask = BUTTON1_PRESSED | BUTTON1_RELEASED | REPORT_MOUSE_POSITION;
        mmask_t requested = mask;
#ifdef BUTTON5_PRESSED
        requested |= BUTTON4_PRESSED | BUTTON5_PRESSED;
#endif
        if (!has_key(KEY_MOUSE) || (mousemask(requested, nullptr) & mask) != mask) {
            mousemask(0, nullptr);
            native = true;
            return;
        }
        mouseinterval(0);
        // Request motion only while a button is pressed. ncurses handles
        // the terminal's mouse encoding and decodes coordinates for us.
        fputs("\033[?1002h", stdout);
    } else {
        fputs("\033[?1002l", stdout);
        mousemask(0, nullptr);
    }
    fflush(stdout);
    tracking = enable;
}

Event Screen::mouseEvent() {
    MEVENT event{};
    if (getmouse(&event) != OK || !tracking || pasting) return {Key::Idle};
    const int x = event.x, y = event.y;
    if (x < 0 || y < 0 || x >= COLS || y >= LINES) {
        pointer = {};
        return {Key::Redraw};
    }
#ifdef BUTTON5_PRESSED
    if (!pointer.down && (event.bstate & BUTTON4_PRESSED)) return {Key::WheelUp};
    if (!pointer.down && (event.bstate & BUTTON5_PRESSED)) return {Key::WheelDown};
#endif
    if (wheelOnly) return {Key::Idle};
    if (!pointer.down && (event.bstate & BUTTON1_PRESSED)) {
        const bool repeat = pointer.x == x && pointer.y == y && pointer.lastClick.isValid()
                         && pointer.lastClick.elapsed() < 400 && pointer.clicks < 3;
        pointer.clicks = repeat ? pointer.clicks + 1 : 1;
        pointer.x = x;
        pointer.y = y;
        pointer.down = true;
        pointer.lastClick.invalidate();
    }
    if (!pointer.down) return {Key::Idle};
    pointer.endX = x;
    pointer.endY = y;
    if (event.bstate & BUTTON1_RELEASED) {
        pointer.down = false;
        if (x == pointer.x && y == pointer.y) pointer.lastClick.start();
        const QString text = selectedText(false);
        if (!text.isEmpty() && !copyText(text)) {
            nativeSelection();
            copyFailed = true;
            copied.start();
        }
    }
    return {Key::Redraw};
}

// Read the rendered cells, never the input buffer or an unrounded operand.
// Keep a cell offset for each glyph so a wide character is copied once even
// when the pointer touches only its second cell.
QString Screen::selectedText(bool highlight) {
    const bool click = pointer.x == pointer.endX && pointer.y == pointer.endY;
    if (click && pointer.clicks < 2) return {};
    const int savedX = getcurx(stdscr), savedY = getcury(stdscr);
    const int first = qMin(pointer.y, pointer.endY), last = qMax(pointer.y, pointer.endY);
    const bool reverse = pointer.y > pointer.endY || (first == last && pointer.x > pointer.endX);
    const int start = reverse ? pointer.endX : pointer.x;
    const int stop = reverse ? pointer.x : pointer.endX;
    QStringList result;
    std::vector<wchar_t> buffer(COLS + 1);
    for (int row = first; row <= last; ++row) {
        if (mvinnwstr(row, 0, buffer.data(), COLS) == ERR) continue;
        const std::wstring line(buffer.data());
        std::vector<int> pos{0};
        for (auto c : line) pos.push_back(pos.back() + qMax(0, wcwidth(c)));
        auto index = [&](int col) {
            return int(std::upper_bound(pos.begin(), pos.end(), col) - pos.begin()) - 1;
        };
        const int anchor = index(pointer.x);
        if (anchor >= int(line.size())) continue;
        if (line.find_first_of(L"╭╰") != line.npos && line.find_first_of(L"╮╯") != line.npos) continue;
        const auto edge = wcwidth(L'╭') == 1 ? L"│╭╮╰╯─" : L"|";
        if (line.find_first_of(edge, anchor) == size_t(anchor)) continue;
        const auto left = line.find_last_of(edge, anchor);
        const auto right = line.find_first_of(edge, anchor);
        int begin = left == line.npos ? 0 : int(left + 1);
        int end = right == line.npos ? int(line.size()) : int(right);
        if (begin == 1 && line[begin] == L'›') ++begin;
        if (click && anchor < begin) continue;
        if (!click) {
            if (row == first) begin = qMax(begin, index(start));
            if (row == last) end = qMin(end, index(stop) + 1);
        } else if (pointer.clicks == 2) {
            // Include a leading sign and the sign in a scientific exponent.
            if (iswspace(line[anchor])) continue;
            int a = anchor, b = anchor + 1;
            while (a > begin && !iswspace(line[a - 1])) --a;
            while (b < end && !iswspace(line[b])) ++b;
            begin = a;
            end = b;
        }
        while (begin < end && iswspace(line[begin])) ++begin;
        while (end > begin && iswspace(line[end - 1])) --end;
        if (begin >= end) continue;
        if (highlight) mvchgat(row, pos[begin], pos[end] - pos[begin], A_REVERSE | A_BOLD, 0, nullptr);
        result << QString::fromStdWString(line.substr(begin, end - begin));
    }
    move(savedY, savedX);
    return result.join('\n');
}

bool Screen::finish() {
    const int x = getcurx(stdscr), y = getcury(stdscr);
    if (pointer.down) selectedText(true);
    if (copied.isValid()) {
        const auto label = (copyFailed ? QObject::tr("Clipboard unavailable") : QObject::tr("Copied")).toStdWString();
        move(LINES - 1, 0);
        clrtoeol();
        attrset(A_BOLD | COLOR_PAIR(copyFailed ? 4 : 2));
        mvaddnwstr(LINES - 1, 1, label.c_str(), COLS - 2);
        attrset(A_NORMAL);
        move(y, x);
    }
    return refresh() != ERR;
}
}
