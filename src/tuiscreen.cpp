#include "tuiscreen.h"
#include <QObject>
#include <csignal>
#include <cwchar>
#include <cwctype>
#include <poll.h>
#include <sys/ioctl.h>
#include <unistd.h>
#include <curses.h>

namespace {
volatile sig_atomic_t stopping, resizing, suspending, interrupted;

void notify(int signal) {
    switch (signal) {
    case SIGWINCH: case SIGCONT: resizing = 1; break;
    case SIGTSTP: suspending = 1; break;
    case SIGINT: interrupted = 1; break;
    default: stopping = 1; break;
    }
}

constexpr int pasteBegin = KEY_MAX + 1;
constexpr int pasteEnd = KEY_MAX + 2;

// Never interpret input, translated labels or session data as terminal controls.
std::wstring printable(const QString &text) {
    auto result = text.toStdWString();
    for (auto &c : result)
        if (wcwidth(c) < 0 || !c) c = L' ';
    return result;
}

void put(int row, int col, const std::wstring &text, int width, int style = A_NORMAL) {
    int count = 0;
    for (const auto c : text) {
        width -= wcwidth(c);
        if (width < 0) break;
        ++count;
    }
    if (!count) return;
    attrset(style);
    mvaddnwstr(row, col, text.data(), count);
    attrset(A_NORMAL);
}
}

namespace Tui {
void Screen::pasteMode(bool enabled) {
    // ncurses has no bracketed paste mode. Keep native mouse selection.
    if (!pasteSupported) return;
    fputs(enabled ? "\033[?2004h" : "\033[?2004l", stdout);
    fflush(stdout);
}

bool Screen::open(bool color) {
    // Install before newterm so ncurses leaves our signal handlers in place.
    struct sigaction action{};
    action.sa_handler = notify;
    sigemptyset(&action.sa_mask);
    for (int signal : {SIGWINCH, SIGCONT, SIGTSTP, SIGINT, SIGTERM, SIGHUP, SIGQUIT, SIGPIPE})
        if (sigaction(signal, &action, nullptr)) return false;
    terminal = newterm(nullptr, stdout, stdin);
    if (!terminal) return false;
    if (!tigetstr("cup") || !tigetstr("smcup") || !tigetstr("rmcup") ||
        cbreak() == ERR || noecho() == ERR || nonl() == ERR || keypad(stdscr, true) == ERR)
        return false;
    curs_set(1);
    set_escdelay(40);
    wtimeout(stdscr, 75);
    if (color && has_colors() && start_color() == OK && use_default_colors() == OK) {
        init_pair(1, COLOR_BLUE, -1);
        init_pair(2, COLOR_GREEN, -1);
        init_pair(3, COLOR_CYAN, -1);
    }
    pasteSupported = define_key("\033[200~", pasteBegin) == OK && define_key("\033[201~", pasteEnd) == OK;
    pasteMode(true);
    return resize();
}

Screen::~Screen() {
    if (!terminal) return;
    pasteMode(false);
    curs_set(1);
    endwin();
    delscreen(terminal);
}

bool Screen::resize() {
    winsize size{};
    if (ioctl(STDOUT_FILENO, TIOCGWINSZ, &size) < 0) return false;
    if (size.ws_row && size.ws_col && is_term_resized(size.ws_row, size.ws_col))
        if (resizeterm(size.ws_row, size.ws_col) == ERR) return false;
    clearok(stdscr, true);
    return true;
}

Event Screen::next() {
    if (stopping) return {Key::Close};
    if (suspending) {
        suspending = 0;
        pasteMode(false);
        curs_set(1);
        endwin();
        raise(SIGSTOP);
        if (reset_prog_mode() == ERR) return {Key::Error};
        pasteMode(true);
        resizing = 1;
    }
    if (resizing) {
        resizing = 0;
        return {resize() ? Key::Redraw : Key::Error};
    }
    if (interrupted) {
        interrupted = 0;
        pasting = false;
        return {Key::Cancel};
    }
    wint_t c = 0;
    const int status = get_wch(&c);
    if (status == ERR) {
        pollfd fd{STDIN_FILENO, POLLIN, 0};
        if (poll(&fd, 1, 0) > 0 && (fd.revents & (POLLHUP | POLLERR | POLLNVAL))) return {Key::Close};
        return {Key::Idle};
    }
    if (status == KEY_CODE_YES) {
        if (c == KEY_RESIZE) return {Key::Redraw};
        if (c == pasteBegin) pasting = true;
        if (c == pasteEnd) {
            pasting = false;
            return {Key::Redraw};
        }
        if (pasting) return {Key::Idle};
        switch (c) {
        case KEY_ENTER: return {Key::Enter};
        case KEY_BACKSPACE: return {Key::Backspace};
        case KEY_DC: return {Key::Delete};
        case KEY_LEFT: return {Key::Left};
        case KEY_RIGHT: return {Key::Right};
        case KEY_HOME: return {Key::Home};
        case KEY_END: return {Key::End};
        default: return {Key::Idle};
        }
    }
    if (pasting && iswspace(c)) c = ' ';
    if (!pasting) {
        switch (c) {
        case '\n': case '\r': return {Key::Enter};
        case 4: case 17: return {Key::Quit};
        case 8: case 127: return {Key::Backspace};
        case 12: clearok(stdscr, true); return {Key::Redraw};
        case 21: return {Key::Cancel};
        case 26: suspending = 1; return {Key::Idle};
        }
    }
    if (iswprint(c) && wcwidth(c) >= 0) return {Key::Text, wchar_t(c)};
    return {Key::Idle};
}

bool Screen::small() const {
    return COLS < 40 || LINES < 10;
}

bool Screen::draw(const QString &session, const QString &value, const QString &message,
                  const std::wstring &draft, size_t cursor) {
    if (pasting) return true;
    erase();
    const auto edit = printable(draft.empty() ? QObject::tr("Ctrl+D  Quit") : QObject::tr("Ctrl+U  Clear"));
    if (small()) {
        curs_set(0);
        put(0, 0, printable(QObject::tr("Resize to 40 x 10")), COLS, A_BOLD);
        if (LINES > 1) put(1, 0, edit, COLS);
    } else {
        curs_set(1);
        const int width = COLS - 2;
        put(0, 1, L"OmaRPN", width, A_BOLD | COLOR_PAIR(1));
        put(0, 10, printable(session), width - 16);
        put(0, COLS - 8, std::to_wstring(COLS) + L"x" + std::to_wstring(LINES), 7);
        mvhline(1, 1, '-', width);
        put(LINES - 6, 1, L"X 1", 3, A_BOLD | COLOR_PAIR(2));
        auto x = printable(value);
        int cells = wcswidth(x.data(), x.size());
        if (cells > width - 5) {
            put(LINES - 6, 6, x, width - 8);
            put(LINES - 6, COLS - 4, L"...", 3);
        } else put(LINES - 6, COLS - 1 - cells, x, cells, A_BOLD);
        mvhline(LINES - 5, 1, '-', width);
        put(LINES - 4, 1, printable(message), width);
        auto hints = printable(QObject::tr("Enter  Run")) + L"   " + edit;
        auto more = hints + L"   " + printable(QObject::tr("Ctrl+L  Redraw"));
        if (wcswidth(more.data(), more.size()) <= width) hints = more;
        put(LINES - 1, 1, hints, width, A_BOLD);
        put(LINES - 3, 1, L">", 1, A_BOLD | COLOR_PAIR(3));
        size_t start = cursor;
        int left = 0;
        while (start && left + wcwidth(draft[start - 1]) < width - 2)
            left += wcwidth(draft[--start]);
        put(LINES - 3, 3, draft.substr(start), width - 2);
        move(LINES - 3, 3 + left);
    }
    return refresh() != ERR;
}
}
