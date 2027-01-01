#include "tuiscreen.h"
#include "terminalinput.h"
#include "terminal.h"
#include "askstyle.h"
#include "modelprompt.h"
#include <QDir>
#include <QFileInfo>
#include <QObject>
#include <QStandardPaths>
#include <QProcess>
#include <cerrno>
#include <csignal>
#include <cwchar>
#include <cwctype>
#include <poll.h>
#include <vector>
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
    // ncurses has no bracketed paste mode.
    if (!enabled) track(false);
    if (!pasteSupported) return;
    fputs(enabled ? "\033[?2004h" : "\033[?2004l", stdout);
    fflush(stdout);
}

bool Screen::open(bool color, bool highlight) {
    // Install before newterm so ncurses leaves our signal handlers in place.
    struct sigaction action{};
    action.sa_handler = notify;
    sigemptyset(&action.sa_mask);
    for (int signal : {SIGWINCH, SIGCONT, SIGTSTP, SIGINT, SIGTERM, SIGHUP, SIGQUIT, SIGPIPE})
        if (sigaction(signal, &action, nullptr)) return false;
    // ncurses on Darwin can leave the shell's original control flags changed.
    termios original{};
    if (tcgetattr(STDIN_FILENO, &original)) return false;
    shellMode = original;
    terminal = newterm(nullptr, stdout, stdin);
    if (!terminal) return false;
    if (!tigetstr("cup") || !tigetstr("smcup") || !tigetstr("rmcup") ||
        cbreak() == ERR || noecho() == ERR || nonl() == ERR || keypad(stdscr, true) == ERR)
        return false;
#ifdef Q_OS_MACOS
    // Darwin still handles Ctrl+O (discard), Ctrl+Y (delayed suspend) and
    // Ctrl+T (status) in cbreak mode. Preserve ISIG and flow control.
    termios programMode{};
    if (tcgetattr(STDIN_FILENO, &programMode)) return false;
    programMode.c_lflag &= ~IEXTEN;
    if (tcsetattr(STDIN_FILENO, TCSANOW, &programMode) || def_prog_mode() == ERR)
        return false;
#endif
    curs_set(1);
    set_escdelay(40);
    if (color && has_colors() && start_color() == OK && use_default_colors() == OK) {
        init_pair(1, COLOR_BLUE, -1);
        init_pair(2, COLOR_GREEN, -1);
        init_pair(3, COLOR_CYAN, -1);
        init_pair(4, COLOR_RED, -1);
        init_pair(5, COLOR_YELLOW, -1);
        init_pair(6, COLOR_MAGENTA, -1);
        highlightInput = highlight;
    }
    // Reserve Alt shortcuts without interpreting their Escape prefix as a
    // request to discard the draft. Do not override terminfo function keys.
    define_key("\033e", KEY_MAX + 13);
    define_key("\033y", KEY_MAX + 12);
    define_key("\033r", KEY_MAX + 9);
    define_key("\033h", KEY_MAX + 8);
    define_key("\033m", KEY_MAX + 7);
    define_key("\033p", KEY_MAX + 11);
    define_key("\033s", KEY_MAX + 10);
    define_key("\033[1;5D", KEY_MAX + 4);
    define_key("\033[1;5C", KEY_MAX + 5);
    define_key("\033[1;2D", KEY_SLEFT);
    define_key("\033[1;2C", KEY_SRIGHT);
    define_key("\033[13;2u", KEY_MAX + 6);
    define_key("\033[27;2;13~", KEY_MAX + 6);
    pasteSupported = define_key("\033[200~", pasteBegin) == OK && define_key("\033[201~", pasteEnd) == OK;
    const bool local = qEnvironmentVariableIsEmpty("SSH_CONNECTION") &&
                       qEnvironmentVariableIsEmpty("SSH_CLIENT") && qEnvironmentVariableIsEmpty("SSH_TTY");
#ifdef Q_OS_MACOS
    if (local) clipboard = QStandardPaths::findExecutable("pbcopy");
#else
    const auto display = qEnvironmentVariable("WAYLAND_DISPLAY");
    const auto runtime = qEnvironmentVariable("XDG_RUNTIME_DIR");
    const bool wayland = !display.isEmpty() && (QDir::isAbsolutePath(display) || !runtime.isEmpty()) &&
                         QFileInfo::exists(QDir(runtime).filePath(display));
    if (local && wayland) clipboard = QStandardPaths::findExecutable("wl-copy");
#endif
    pasteMode(true);
    return resize();
}

bool Screen::copyText(const QString &text) {
    copied.invalidate();
    copyFailed = false;
    if (clipboard.isEmpty() || text.isEmpty()) return false;
    QProcess writer;
    writer.setStandardOutputFile(QProcess::nullDevice());
    writer.setStandardErrorFile(QProcess::nullDevice());
#ifdef Q_OS_MACOS
    writer.start(clipboard);
#else
    writer.start(clipboard, {"--type", "text/plain;charset=utf-8"});
#endif
    if (!writer.waitForStarted(1000)) return false;
    const auto bytes = text.toUtf8();
    const auto sent = writer.write(bytes);
    writer.closeWriteChannel();
    if (!writer.waitForFinished(1500)) {
        writer.kill();
        writer.waitForFinished();
        return false;
    }
    if (sent != bytes.size() || writer.bytesToWrite() || writer.exitStatus() != QProcess::NormalExit ||
        writer.exitCode() != 0) return false;
    copied.start();
    return true;
}

bool Screen::restoreShell() const {
    if (!shellMode) return true;
    while (tcsetattr(STDIN_FILENO, TCSANOW, &*shellMode) != 0)
        if (errno != EINTR) return false;
    return true;
}

Screen::~Screen() {
    if (terminal) {
        pasteMode(false);
        curs_set(1);
        endwin();
        delscreen(terminal);
    }
    restoreShell();
}

bool Screen::resize() {
    pointer = {};
    winsize size{};
    if (ioctl(STDOUT_FILENO, TIOCGWINSZ, &size) < 0) return false;
    if (size.ws_row && size.ws_col && is_term_resized(size.ws_row, size.ws_col))
        if (resizeterm(size.ws_row, size.ws_col) == ERR) return false;
    clearok(stdscr, true);
    return true;
}

Event Screen::next(int timeout) {
    if (stopping) return {Key::Close};
    if (copied.isValid() && copied.elapsed() >= 1200) {
        copied.invalidate();
        copyFailed = false;
        return {Key::Redraw};
    }
    if (suspending) {
        suspending = 0;
        pasteMode(false);
        curs_set(1);
        endwin();
        if (!restoreShell()) return {Key::Error};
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
        const bool dragging = pointer.down;
        pointer = {};
        return {dragging ? Key::Redraw : Key::Interrupt};
    }
    wtimeout(stdscr, timeout);
    wint_t c = 0;
    const int status = get_wch(&c);
    if (status == ERR) {
        pollfd fd{STDIN_FILENO, POLLIN, 0};
        if (poll(&fd, 1, 0) > 0 && (fd.revents & (POLLHUP | POLLERR | POLLNVAL))) return {Key::Close};
        return {Key::Idle};
    }
    if (status == KEY_CODE_YES && c == KEY_MOUSE) return mouseEvent();
    const bool cancelDrag = pointer.down && (c == 27 || c == 7 || c == 3);
    pointer = {};
    if (cancelDrag) return {Key::Redraw};
    if (status == KEY_CODE_YES) {
        if (c == KEY_RESIZE) return {Key::Redraw};
        if (c == pasteBegin && !pasting) { pasted.clear(); pasting = true; }
        if (c == pasteEnd && pasting) {
            pasting = false;
            auto text = QString::fromStdWString(pasted);
            text.replace("\r\n", "\n").replace('\r', '\n');
            pasted.clear();
            return {Key::Paste, 0, text.toStdWString()};
        }
        if (pasting) return {Key::Idle};
        switch (c) {
        case KEY_MAX + 13: return {Key::External};
        case KEY_MAX + 12: return {Key::CopyExpression};
        case KEY_MAX + 11: return {Key::Panel, 'P'};
        case KEY_MAX + 10: return {Key::Panel, 'S'};
        case KEY_MAX + 9: return {Key::Panel, 'R'};
        case KEY_MAX + 8: return {Key::Panel, 'H'};
        case KEY_MAX + 7: return {Key::Panel, 'M'};
        case KEY_MAX + 6: return {Key::Newline};
        case KEY_ENTER: return {Key::Enter};
        case KEY_BACKSPACE: return {Key::Backspace};
        case KEY_DC: return {Key::Delete};
        case KEY_F(1): return {Key::Help};
        case KEY_F(3): return {Key::Panel, 3};
        case KEY_F(4): return {Key::Panel, 4};
        case KEY_F(5): return {Key::Panel, 5};
        case KEY_F(6): return {Key::Panel, 6};
        case KEY_BTAB: return {Key::BackTab};
        case KEY_F(7): return {Key::Panel, 7};
        case KEY_F(8): return {Key::Panel, 8};
        case KEY_F(11): return {Key::Inspect};
        case KEY_F(12): return {Key::Panel, 12};
        case KEY_UP: return {Key::Up};
        case KEY_DOWN: return {Key::Down};
        case KEY_PPAGE: return {Key::PageUp};
        case KEY_NPAGE: return {Key::PageDown};
        case KEY_MAX + 4: return {Key::WordLeft};
        case KEY_MAX + 5: return {Key::WordRight};
        case KEY_SLEFT: return {Key::SelectLeft};
        case KEY_SRIGHT: return {Key::SelectRight};
        case KEY_LEFT: return {Key::Left};
        case KEY_RIGHT: return {Key::Right};
        case KEY_HOME: return {Key::Home};
        case KEY_END: return {Key::End};
        default: return {Key::Idle};
        }
    }
    if (pasting) {
        if (c == '\n' || c == '\r' || iswprint(c)) pasted += wchar_t(c);
        else if (c == '\t') pasted += L'\t';
        return {Key::Idle};
    }
    if (!pasting) {
        switch (c) {
        case '\n': case '\r': return {Key::Enter};
        case 20: return {Key::Debug};
        case 2: return {Key::Breakpoint};
        case 4: return {Key::Quit};
        case 8: case 127: return {Key::Backspace};
        case 12: clearok(stdscr, true); return {Key::Redraw};
        case 1: return {Key::Home};
        case 5: return {Key::End};
        case 15: return {Key::Actions};
        case 9: return {Key::Tab};
        case 18: return {Key::Search};
        case 16: return {Key::Previous};
        case 14: return {Key::Next};
        case 7: case 27: return {Key::Escape};
        case 21: return {small() ? Key::Cancel : Key::CutStart};
        case 11: return {Key::CutEnd};
        case 23: return {Key::CutWord};
        case 25: return {Key::Yank};
        case 31: return {Key::UndoEdit};
        case 26: suspending = 1; return {Key::Idle};
        }
    }
    if (iswprint(c) && wcwidth(c) >= 0) return {Key::Text, wchar_t(c)};
    return {Key::Idle};
}

bool Screen::small() const {
    return COLS < 40 || LINES < 10;
}

int Screen::draftWidth() const {
    return qMax(2, COLS - 4);
}

int Screen::stackPageSize() const {
    // Leave at least six stack rows when showing the two-line stored preview.
    return pageSize(Page::None) - (LINES >= 15 ? 5 : 0);
}

int Screen::pageSize(Page page) const {
    const bool filter = page == Page::Shortcuts || page == Page::Actions;
    const int gap = LINES >= 24 ? 1 : 0;
    return qMax(1, LINES - 4 - gap - (filter ? 3 + gap : 0));
}

namespace {
int cells(const std::wstring &s) {
    return wcswidth(s.data(), s.size());
}

void right(int row, int col, int width, const QString &value, int style = A_NORMAL) {
    const auto text = printable(value);
    const int length = cells(text);
    if (length <= width) {
        put(row, col + width - length, text, length, style);
        return;
    }
    // Keep the sign and the exponent or unit suffix when the middle is clipped.
    const int tail = (width - 3) / 2;
    int used = 0;
    size_t start = text.size();
    while (start && used + wcwidth(text[start - 1]) <= tail) used += wcwidth(text[--start]);
    put(row, col, text, width - used - 3, style);
    put(row, col + width - used - 3, L"...", 3, style);
    put(row, col + width - used, text.substr(start), used, style);
}

void appHeader(const QString &label = {}, bool shortcut = false) {
    put(0, 1, L"OmaRPN", 6, A_BOLD | COLOR_PAIR(1));
    static const QString version = QStringLiteral("v" OMARPN_VERSION);
    const auto text = printable(label);
    int width = COLS - 10;
    if (cells(text) + 2 + version.size() <= width) {
        right(0, 9, width, version, A_DIM | COLOR_PAIR(3));
        width -= version.size() + 2;
    }
    if (shortcut) right(0, 9, width, label, COLOR_PAIR(3));
    else if (!text.empty()) put(0, 9, text, width, A_BOLD);
}

void inputLine(int row, const Draft &draft, const std::wstring &marker) {
    const int col = cells(marker) + 2;
    const int width = COLS - col - 1;
    if (marker == L"[y/N]?" || marker == L"[y/N/always]?") {
        put(row, 1, marker, col - 2);
        put(row, 2, L"y", 1, COLOR_PAIR(2));
        put(row, 4, L"N", 1, A_BOLD);
        put(row, col - 2, L"?", 1, A_BOLD | COLOR_PAIR(3));
    } else put(row, 1, marker, col - 2, A_BOLD | COLOR_PAIR(3));
    size_t start = draft.cursor;
    int left = 0;
    while (start && left + wcwidth(draft.text[start - 1]) < width)
        left += wcwidth(draft.text[--start]);
    int x = col;
    for (size_t i = start; i < draft.text.size(); ++i) {
        const int n = wcwidth(draft.text[i]);
        if (x + n > COLS - 1) break;
        const int style = i >= draft.first() && i < draft.last() ? A_REVERSE : A_NORMAL;
        put(row, x, draft.text.substr(i, 1), n, style);
        x += n;
    }
    move(row, col + left);
}

void frame(int top, int left, int bottom, int width, const QString &title = {}) {
    const bool rounded = wcwidth(L'╭') == 1 && wcwidth(L'─') == 1;
    const int style = title.isEmpty() ? COLOR_PAIR(3) : A_DIM;
    const std::wstring rule(width - 2, rounded ? L'─' : L'-');
    put(top, left, (rounded ? L"╭" : L"+") + rule + (rounded ? L"╮" : L"+"), width, style);
    put(bottom, left, (rounded ? L"╰" : L"+") + rule + (rounded ? L"╯" : L"+"), width, style);
    for (int row = top + 1; row < bottom; ++row) {
        const auto side = rounded ? L"│" : L"|";
        put(row, left, side, 1, style);
        put(row, left + width - 1, side, 1, style);
    }
    if (!title.isEmpty()) put(top, left + 2, printable(" " + title + " "), width - 4, A_BOLD);
}

// Coordinates include the frame. Keep titles and security notices intact.
struct ScrollFrame {
    int top, bottom, left, rightEdge, titleEnd, topReserve = 0;

    void draw(int first, int total, bool framed = true, int bottomReserve = 0) const {
        const int height = bottom - top - 1;
        if (height <= 0 || total <= height) return;
        const int remaining = total - height - first;
        if (framed) {
            const int thumb = qMax(1, int(qint64(height) * height / total));
            const int offset = int(qint64(first) * (height - thumb) / (total - height));
            // Reverse the existing border so selection still recognizes the edge.
            for (int i = 0; i < thumb; ++i)
                mvchgat(top + 1 + offset + i, rightEdge, 1, A_REVERSE, COLOR_PAIRS > 3 ? 3 : 0, nullptr);
        }
        const int style = A_BOLD | COLOR_PAIR(5);
        const int width = rightEdge - left + 1;
        int start = titleEnd + 1;
        QString below;
        if (first) {
            const auto up = " ↑ " + QObject::tr("%1 more").arg(first) + " ";
            const int size = cells(printable(up));
            if (start + size <= rightEdge - 1 - topReserve) {
                put(top, start, printable(up), size, style);
                start += size + 1;
            } else below = up;
        }
        if (remaining) below += " ↓ " + QObject::tr("%1 more").arg(remaining) + " ";
        const int available = width - 4 - bottomReserve;
        if (cells(printable(below)) > available)
            below = (below.contains("↑") ? QString(" ↑%1 ").arg(first) : QString()) +
                    (remaining ? QString(" ↓%1 ").arg(remaining) : QString());
        const int size = cells(printable(below));
        if (size && size <= available)
            put(bottom, left + 2 + (available - size) / 2, printable(below), size, style);

        const auto range = (width < 50 ? QString("%1–%2/%3") : QObject::tr("%1–%2 of %3"))
                               .arg(first + 1).arg(first + height).arg(total);
        const auto label = printable(" " + range + " ");
        const int column = rightEdge - 1 - topReserve - cells(label);
        if (column >= start) put(top, column, label, cells(label), A_DIM);
    }
};

void resizeNotice(const std::wstring &hint = {}) {
    const auto message = printable(QObject::tr("Resize to 40 x 10"));
    const bool boxed = LINES >= 4 && COLS >= 4 + qMax(cells(message), cells(hint));
    if (boxed) frame(0, 0, 2, COLS, "OmaRPN");
    put(boxed ? 1 : 0, boxed ? 2 : 0, message, COLS, A_BOLD);
    if (LINES > 1) put(boxed ? 3 : 1, boxed ? 1 : 0, hint, COLS);
}

// Keep all 22 LCD cells available even when the horizontal rules cannot fit.
void panel(const QStringList &lines, int top, bool border, int count = 7) {
    const int col = (COLS - 24) / 2;
    if (border) frame(top - 1, col, top + count, 24, QObject::tr("Program"));
    for (int i = 0; i < count; ++i) {
        if (!border) {
            const auto side = wcwidth(L'│') == 1 ? L"│" : L"|";
            put(top + i, col, side, 1, A_DIM);
            put(top + i, col + 23, side, 1, A_DIM);
        }
        put(top + i, col + 1, printable(lines.value(i)), 22);
    }
}

void indicators(const View &view, int row, int width) {
    // The longest fields are GRAD, DEC and 64 bit.
    const auto text = printable(QString(" %1  %2  %3 ")
                                    .arg(view.angle, -8).arg(view.base, -3)
                                    .arg(view.wordSize, 6));
    put(row, width - 2 - cells(text), text, cells(text), A_BOLD | COLOR_PAIR(3));
}

void workspace(const View &view, int last) {
    const int gap = LINES >= 24 ? 1 : 0;
    const int top = view.frozen.isEmpty() ? 1 + gap : (last >= 7 ? 5 : 4);
    const int recent = COLS >= 80 && LINES >= 24 && last - top >= 9 ? qMin(8, 3 + (LINES - 24) / 5) : 0;
    const int bottom = last - (recent ? recent + 2 + gap : 0);
    const int divider = !view.hideMemory && COLS >= 96 && LINES >= 20 &&
                        bottom - top > view.memory.size() ? COLS * 3 / 5 : 0;
    const int width = divider ? divider - 2 : COLS;
    const int depth = view.stack.size();
    frame(top, 0, bottom, width, QObject::tr("Stack") + QString(" [%1]").arg(depth));
    indicators(view, top, width);
    int visible = bottom - top - 1;
    if (depth > visible && visible > 2) {
        --visible;
        put(top + 1, 2, printable(QObject::tr("%1 more").arg(depth - visible)), width - 4, A_DIM);
    }
    if (!depth) right(bottom - 1, 2, width - 4, QObject::tr("Empty stack"), A_DIM);
    for (int level = 1; level <= qMin(depth, visible); ++level) {
        const auto label = level == 1 ? L"X 1" : level == 2 ? L"Y 2" : std::to_wstring(level);
        const int style = level == 1 ? A_BOLD | COLOR_PAIR(2) : level == 2 ? COLOR_PAIR(3) : A_NORMAL;
        put(bottom - level, 5 - cells(label), label, 3, style);
        right(bottom - level, 7, width - 9, view.stack[depth - level], style);
    }
    if (divider) {
        frame(top, divider, bottom, COLS - divider, QObject::tr("Memory"));
        for (int i = 0; i < view.memory.size(); ++i) {
            put(top + 1 + i, divider + 2, std::wstring(1, L'A' + i), 1, COLOR_PAIR(3));
            right(top + 1 + i, divider + 5, COLS - divider - 7, view.memory[i]);
        }
    }
    if (recent) {
        frame(last - recent - 1, 0, last, COLS, QObject::tr("Results"));
        for (int i = 0; i < qMin<qsizetype>(recent, view.results.size()); ++i)
            put(last - 1 - i, 2, printable(view.results[view.results.size() - 1 - i]), COLS - 4);
    }
}

struct PanelRow {
    std::wstring text;
    int pair = 0;
    size_t boldFrom = std::wstring::npos, boldUntil = std::wstring::npos;
    bool dim = false;
    int style = A_NORMAL;
    size_t labelLength = 0;

    void decorate(const Terminal::AskRowStyle &style, size_t start) {
        if (!start)
            pair = style.mark == u'✓' ? 2 : style.mark == u'✗' ? 4 : style.mark == u'○' ? 5 : 0;
        if (style.command >= 0)
            boldFrom = size_t(style.command) > start ? size_t(style.command) - start : 0;
    }

    void draw(int y, int x, int width, int base = A_NORMAL) const {
        put(y, x, text, width, dim ? A_DIM : base | style);
        if (labelLength) put(y, x, text.substr(0, labelLength), width, COLOR_PAIR(3));
        if (pair) put(y, x + 2, text.substr(2, 1), 1, COLOR_PAIR(pair));
        if (boldFrom < text.size()) {
            const int offset = cells(text.substr(0, boldFrom));
            put(y, x + offset, text.substr(boldFrom, boldUntil - boldFrom), width - offset, A_BOLD);
        }
    }
};

void report(const QStringList &lines, int &scroll, int height, const QString &title, bool preview = false, int left = 0,
            const QString &scheme = {}) {
    // Wrap the original strings afresh on resize. Never feed display text back to the engine.
    const int top = LINES - 3 - height;
    const int margin = title.isEmpty() ? 0 : 2;
    int titleEnd = left + 4 + cells(printable(title));
    if (margin) frame(top, left, LINES - 2, COLS - left, title);
    const int width = COLS - left - 2 * margin;
    std::vector<PanelRow> rows;
    const bool modelHelp = title == QObject::tr("Help") &&
        (lines.value(0) == "/llm COMMAND" || lines.value(0) == "/ask QUESTION");
    const bool capabilities = title == QObject::tr("Model Capabilities");
    const bool checklist = capabilities || title == "/ask" || title == QObject::tr("LLM Status");
    const int noticeStyle = A_BOLD | COLOR_PAIR(scheme == "https" ? 2 : 4);
    int noticeRows = 0;
    if (scheme == "http" || scheme == "https") {
        const auto message = scheme == "https" ? QObject::tr("Using encrypted communications to API")
                                               : QObject::tr("Using unencrypted communications to API");
        const auto notice = printable(message);
        const int column = 5 + cells(printable(title));
        if (column + cells(notice) + 3 <= COLS) {
            titleEnd = column + cells(notice) + 2;
            put(top, column, L" " + notice + L" ", COLS - column - 1, noticeStyle);
        } else {
            // Keep the entire notice readable on narrow terminals.
            std::wstring row;
            for (const auto &word : message.split(' ')) {
                const auto next = row.empty() ? printable(word) : row + L" " + printable(word);
                if (cells(next) > width && !row.empty()) {
                    rows.push_back({row});
                    row = printable(word);
                } else row = next;
            }
            rows.push_back({row});
            noticeRows = int(rows.size());
        }
    }
    for (const auto &line : lines) {
        const auto text = printable(line);
        const Terminal::AskRowStyle style(checklist ? line : QString{});
        size_t start = 0;
        do {
            int used = 0;
            size_t end = start;
            while (end < text.size() && used + wcwidth(text[end]) <= width)
                used += wcwidth(text[end++]);
            // Keep each command intact above its description in narrow help panes.
            if (modelHelp && end < text.size()) {
                const auto gap = text.find(L"  ");
                const auto space = !start && gap < end ? gap : text.rfind(L' ', end);
                if (space != text.npos && space > start) end = space;
            }
            if (preview && int(rows.size()) + 1 == height && end < text.size()) {
                right(top + height, margin, width, QString::fromStdWString(text.substr(start)), A_DIM);
                break;
            }
            rows.push_back({text.substr(start, end - start)});
            if (checklist) rows.back().decorate(style, start);
            if (capabilities && !line.startsWith(' ')) rows.back().boldFrom = 0;
            if (modelHelp && !start && line.startsWith('/')) {
                rows.back().boldFrom = 0;
                rows.back().boldUntil = text.find(L"  ");
            }
            start = end;
            if (modelHelp) while (start < text.size() && text[start] == L' ') ++start;
        } while (start < text.size());
    }
    scroll = qBound(0, scroll, qMax(0, int(rows.size()) - height));
    if (!preview) ScrollFrame{top, LINES - 2, left, COLS - 1, titleEnd}.draw(scroll, rows.size(), margin != 0);
    for (int row = 0; row < height && row + scroll < int(rows.size()); ++row)
        rows[row + scroll].draw(top + 1 + row, left + margin, width,
                                row + scroll < noticeRows ? noticeStyle : A_NORMAL);
}
}

static void drawHints(const QStringList &footer, int row = LINES - 1) {
    int col = 1;
    const auto separator = wcwidth(L'•') == 1 ? L"•" : L"·";
    for (const auto &hint : footer) {
        // Bindings and translated shortcut labels use two spaces between key and action.
        const auto split = hint.indexOf("  ");
        const auto key = printable(split < 0 ? hint : hint.left(split));
        const auto action = split < 0 ? std::wstring{} : printable(hint.mid(split + 2));
        const int gap = col == 1 ? 0 : 3;
        const int size = cells(key) + (action.empty() ? 0 : 1 + cells(action));
        if (col + gap + size > COLS - 1) {
            if (col < COLS - 2 && wcwidth(L'…') == 1) put(row, COLS - 2, L"…", 1);
            break;
        }
        if (gap) put(row, col + 1, separator, 1);
        col += gap;
        put(row, col, key, cells(key), split < 0 ? A_NORMAL : A_BOLD | COLOR_PAIR(1));
        if (!action.empty()) put(row, col + cells(key) + 1, action, cells(action), COLORS ? A_DIM : A_NORMAL);
        col += size;
    }
}

static QList<QStringList> browserHints(bool results) {
    const auto edit = QObject::tr("Edit");
    QStringList actions;
    if (results)
        actions << "Enter  " + QObject::tr("Recall") << "→  " + edit << QObject::tr("Space  Inspect");
    else
        actions << "Enter/→  " + edit;
    actions << "Tab  " + (results ? QObject::tr("History") : QObject::tr("Results")) << QObject::tr("Esc  Back");
    const QStringList secondary{"Ctrl+Y  " + QObject::tr("Copy"), "Alt+Y  " + QObject::tr("Expression"),
                                "↑↓  " + QObject::tr("Scroll"), "Home  " + QObject::tr("Newest"),
                                "End  " + QObject::tr("Oldest")};
    QList<QStringList> rows;
    // Keep related shortcuts together and leave room for at least one entry.
    const int limit = qMax(1, LINES - 7);
    for (const auto &group : {actions, secondary}) {
        int used = 0;
        for (const auto &hint : group) {
            const int width = cells(printable(hint)) - 1; // drawHints uses one space after the key.
            if ((!used || used + 3 + width > COLS - 2) && rows.size() < limit) {
                rows.append(QStringList{});
                used = 0;
            }
            rows.last().append(hint);
            used += (used ? 3 : 0) + width;
        }
    }
    return rows;
}

int Screen::panelHeight(bool browser) const {
    if (!browser) return qMax(1, LINES - 8);
    // Tab switches browsers without moving the filter or preview.
    const int footer = qMax(browserHints(true).size(), browserHints(false).size());
    return qMax(1, LINES - 6 - footer);
}

bool Screen::program(const Backend::ProgramDisplay &lcd, const QString &prompt,
                     const Draft *answer, bool overwrite, bool confirming) {
    if (pasting) return true;
    erase();
    track(false);
    curs_set(answer && !small() ? (overwrite ? 2 : 1) : 0);
    if (small()) {
        resizeNotice();
    } else {
        const bool boxed = answer && (!lcd.active || LINES >= 14);
        const int input = LINES - 2 - int(boxed);
        const int end = answer ? input - int(boxed) : LINES - 1;
        const int width = COLS - 4;
        int y = 2;
        if (lcd.active) {
            const int available = end - int(!prompt.isEmpty());
            const bool border = available >= 9;
            const int top = qMax(0, (available - 7) / 2);
            panel(lcd.lines, top, border);
            y = top + 7 + int(border);
        } else {
            appHeader();
            frame(1, 0, end - 1, COLS, QObject::tr("Prompt"));
        }
        auto text = printable(prompt);
        while (!text.empty() && y < end - int(!lcd.active)) {
            size_t n = 0;
            int used = 0;
            while (n < text.size() && used + wcwidth(text[n]) <= width)
                used += wcwidth(text[n++]);
            put(y++, 2, text.substr(0, n), width, A_BOLD);
            text.erase(0, n);
        }
        drawHints({QObject::tr("Esc / Ctrl+G  Cancel")});
        if (boxed) frame(input - 1, 0, input + 1, COLS);
        if (answer) {
            const auto marker = confirming ? L"[y/N]?" : overwrite ? L"_" : L">";
            inputLine(input, *answer, marker);
        }
    }
    return refresh() != ERR;
}

bool Screen::runEditor(const QString &executable, const QStringList &arguments) {
    QProcess editor;
    editor.setProcessChannelMode(QProcess::ForwardedChannels);
    editor.setInputChannelMode(QProcess::ForwardedInputChannel);
    pasteMode(false);
    curs_set(1);
    const bool released = endwin() == OK && restoreShell();
    bool success = false;
    if (released) {
        editor.start(executable, arguments);
        if (editor.waitForStarted()) {
            while (editor.state() != QProcess::NotRunning) {
                if (stopping) {
                    editor.terminate();
                    if (!editor.waitForFinished(1000)) editor.kill();
                }
                if (suspending) {
                    suspending = 0;
                    raise(SIGSTOP);
                }
                editor.waitForFinished(100);
            }
            success = editor.exitStatus() == QProcess::NormalExit && editor.exitCode() == 0;
        }
    }
    // Ctrl+C during the child process belongs to the editor, not the draft.
    interrupted = 0;
    if (reset_prog_mode() == ERR || !resize()) {
        stopping = 1;
        return false;
    }
    pasteMode(true);
    return success && !stopping;
}

void Screen::repaint() {
    promptHints.clear();
    editingHints.clear();
    reportHints.clear();
    clearok(stdscr, true);
}

bool Screen::ask(const QString &message, QString &answer, bool cancellable, bool confirming) {
    Draft response;
    bool redraw = true;
    while (true) {
        if (redraw && !program({}, message, &response, false, confirming)) return false;
        auto event = next();
        redraw = event.key != Key::Idle;
        if (event.key == Key::Close || event.key == Key::Error) {
            stopping = 1;
            return false;
        }
        if (event.key == Key::Escape || event.key == Key::Interrupt || event.key == Key::Quit) {
            if (cancellable) return false;
            response = {};
            continue;
        }
        if (small()) continue;
        if (event.key == Key::Enter) {
            answer = QString::fromStdWString(response.text).trimmed();
            return true;
        }
        if (event.key == Key::Paste)
            for (auto &c : event.paste) if (c == L'\n') c = L' ';
        response.edit(event);
    }
}

bool Screen::confirmModel(const QString &message) {
    // Never accept a clipped destination or pasted approval.
    if (flushinp() == ERR || pasting) return false;
    Draft answer;
    while (true) {
        if (small() || cells(printable(message)) > (LINES - 7) * (COLS - 4)) return false;
        if (!program({}, message, &answer, false, true)) return false;
        const auto event = next();
        if (event.key == Key::Idle || event.key == Key::Redraw) continue;
        if (event.key == Key::Enter) return Terminal::Llm::acceptsPrompt(answer.text);
        if (event.key != Key::Text && event.key != Key::Backspace) return false;
        answer.edit(event);
    }
}

bool Screen::confirm(const QString &message) {
    QString answer;
    return ask(message, answer, true, true) && (answer.toLower() == "y" || answer.toLower() == "yes");
}

QString valueType(const QVariantMap &fields, const View &view) {
    const auto size = fields.value("dimensions").toString();
    if (fields.contains("matrix")) return QObject::tr("Matrix (%1)").arg(size);
    if (fields.contains("vector")) return QObject::tr("Vector (%1)").arg(size);
    if (fields.contains("list")) return QObject::tr("List (%1)").arg(fields.value("count").toInt());
    if (fields.contains("real")) return QObject::tr("Complex");
    if (fields.contains("fraction")) return QObject::tr("Fraction");
    if (fields.contains("decimal")) return QObject::tr("Decimal value");
    if (fields.contains("16")) return QObject::tr("Word") + "  " + view.base + "  " + view.wordSize;
    if (fields.contains("string")) return QObject::tr("String");
    if (fields.contains("program")) return QObject::tr("Program");
    if (fields.contains("expression"))
        return fields.value("notation") == "FUN" ? QObject::tr("FUN expression · eval in radians")
                                                 : QObject::tr("ALG expression · eval in session angle mode");
    return QObject::tr("Value");
}

// Both the inspector and the editor keep the active cell visible under fixed headers.
static void drawGrid(const QStringList &values, int columns, Terminal::GridCursor &cursor,
                     int top, int bottom, const QString &title) {
    const int rows = values.size() / columns;
    const int height = bottom - top - 2;
    const int available = COLS - 9;
    QList<int> widths(columns, 5);
    for (int i = 0; i < values.size(); ++i) {
        auto &width = widths[i % columns];
        width = qBound(width, cells(printable(values.at(i))) + 2, qMin(24, available));
    }
    cursor.firstRow = qBound(qMax(0, cursor.row - height + 1), cursor.firstRow,
                             qMin(cursor.row, qMax(0, rows - height)));
    int first = cursor.column, used = widths[first];
    while (first && used + widths[first - 1] <= available) used += widths[--first];
    cursor.firstColumn = qBound(first, cursor.firstColumn, cursor.column);
    const int end = qMin(rows, cursor.firstRow + height);
    frame(top, 0, bottom, COLS, title);
    const int accent = A_BOLD | COLOR_PAIR(3);
    for (int r = cursor.firstRow; r < end; ++r)
        right(top + 2 + r - cursor.firstRow, 2, 4, QString::number(r + 1), r == cursor.row ? accent : A_DIM);
    int x = 7, c = cursor.firstColumn;
    for (; c < columns && x + widths[c] <= COLS - 2; ++c) {
        const int width = widths[c] - 1;
        right(top + 1, x, width, QString::number(c + 1), c == cursor.column ? accent : A_DIM);
        for (int r = cursor.firstRow; r < end; ++r) {
            const int y = top + 2 + r - cursor.firstRow;
            const bool active = r == cursor.row && c == cursor.column;
            if (active) mvhline(y, x, ' ' | A_REVERSE, width);
            right(y, x, width, values.at(r * columns + c), active ? A_REVERSE : A_NORMAL);
        }
        x += widths[c];
    }
    if (end < rows || c < columns || cursor.firstRow || cursor.firstColumn)
        right(bottom, 2, COLS - 4, QString(" %1–%2/%3 × %4–%5/%6 ").arg(cursor.firstRow + 1)
              .arg(end).arg(rows).arg(cursor.firstColumn + 1).arg(c).arg(columns), accent);
}

static void arrayPanel(const QVariantMap &array, const View &view, Inspector &cursor, int top, int bottom) {
    QStringList values;
    const auto data = array.value("cells").toList();
    for (const auto &cell : data) values << cell.toMap().value("display").toString();
    const auto title = valueType(array, view) + " · " + (cursor.caption.isEmpty() ? QObject::tr("Level %1").arg(cursor.level) : cursor.caption);
    drawGrid(values, array.value("columns").toInt(), cursor, top, bottom, title);
}

static void stackPanel(View &view, int height, const Backend &engine) {
    auto &selection = *view.inspector;
    const int depth = view.stack.size();
    const int top = LINES >= 24 ? 2 : 1;
    const int bottom = top + height + 1;
    if (depth && bottom < LINES - 2) {
        const auto fields = engine.inspectLevel(selection.level);
        const auto title = QObject::tr("Stored") + " · " + valueType(fields, view);
        int offset = 0;
        if (fields.contains("cells")) {
            Inspector preview;
            preview.level = selection.level;
            arrayPanel(fields, view, preview, bottom + 1, LINES - 2);
        } else report({fields.value("literal").toString()}, offset, 2, title, true);
    }
    frame(top, 0, bottom, COLS, QObject::tr("Stack Inspector"));
    if (!depth) {
        right(bottom - 1, 2, COLS - 4, QObject::tr("Empty stack"), A_DIM);
        return;
    }
    right(top, COLS - 12, 10,
          QString(" %1/%2 ").arg(selection.level).arg(depth), COLOR_PAIR(3));
    selection.bottom = qBound(qMax(1, selection.level - height + 1), selection.bottom,
                              qMin(selection.level, qMax(1, depth - height + 1)));
    ScrollFrame{top, bottom, 0, COLS - 1, 4 + cells(printable(QObject::tr("Stack Inspector"))), 11}
        .draw(depth - selection.bottom - height + 1, depth);
    for (int i = 0; i < height && i + selection.bottom <= depth; ++i) {
        const int level = selection.bottom + i;
        const int row = bottom - 1 - i;
        const bool active = selection.level == level;
        const int style = active ? A_REVERSE : A_NORMAL;
        if (active) mvhline(row, 2, ' ' | style, COLS - 4);
        const auto label = level == 1 ? "X 1" : level == 2 ? "Y 2" : QString::number(level);
        right(row, 2, 3, label, style);
        right(row, 7, COLS - 9, view.stack[depth - level], style);
    }
}

static void selectionMarker(int row, int width) {
    mvhline(row, 2, ' ' | A_REVERSE, width);
    put(row, 2, wcwidth(L'›') == 1 ? L"›" : L">", 1, A_REVERSE);
}

static void calculatorPanel(const Panel &panel, int height) {
    curs_set(0);
    const int width = COLS - 4;
    const int top = panel.isBrowser() ? 0 : 1;
    if (!panel.isBrowser()) put(0, 2, printable(panel.status), width, COLOR_PAIR(3) | A_BOLD);
    const int extra = panel.id == "Alt+S" ? qMin(3, height - 1) : 0;
    height -= extra;
    const int filterTop = top + height + 2;
    frame(top, 0, filterTop - 1, COLS, panel.title);
    const int first = qMax(0, panel.selected - height + 1);
    ScrollFrame{top, filterTop - 1, 0, COLS - 1, 4 + cells(printable(panel.title))}.draw(first, panel.matches.size());
    if (panel.matches.isEmpty()) put(top + 1, 2, printable(QObject::tr("No matches")), width);
    int column = 7;
    for (int i = first; i < first + height && i < panel.matches.size(); ++i)
        column = qMax(column, cells(printable(panel.matches[i].key)) + 2);
    column = qMin(column, width / 2);
    for (int i = first; i < first + height && i < panel.matches.size(); ++i) {
        const auto &item = panel.matches[i];
        const int row = top + 1 + i - first;
        const bool active = i == panel.selected;
        if (active) selectionMarker(row, width);
        put(row, 4, printable(item.key), column - 1, active ? A_REVERSE : COLOR_PAIR(3));
        put(row, 4 + column, printable(item.label), width - column - 2, active ? A_REVERSE : A_NORMAL);
    }
    frame(filterTop, 0, filterTop + 3 + extra, COLS, panel.searchable ? QObject::tr("Type to filter") : QString());
    const auto line = panel.searchable ? "/ " + panel.filter :
                      panel.matches.isEmpty() ? QString() : panel.current().label;
    if (panel.searchable && cells(printable(line)) > width) {
        // Keep the end of the filter visible, even when it includes wide characters.
        Draft filter;
        filter.set(panel.filter);
        inputLine(filterTop + 1, filter, L"/");
    } else put(filterTop + 1, 2, printable(line), width);
    const auto details = panel.preview.split('\n');
    for (int i = 0; i <= extra; ++i)
        put(filterTop + 2 + i, 2, printable(details.value(i)), width,
            i ? A_NORMAL : COLOR_PAIR(panel.invalid ? 4 : 2) | A_BOLD);
    if (panel.isBrowser()) {
        int row = filterTop + 4;
        for (const auto &hints : browserHints(panel.id == "Alt+R")) drawHints(hints, row++);
        return;
    }
    QStringList hints{QObject::tr("Esc  Back")};
    if (panel.id == "Alt+P" && panel.tab) {
        QStringList actions{"Tab  " + QObject::tr("Back")};
        if (!panel.matches.isEmpty()) actions << "Del  " + QObject::tr("Delete");
        drawHints(actions);
        return;
    }
    if (!panel.matches.isEmpty() && !panel.invalid && !panel.current().action.isEmpty() &&
        panel.current().action != "info")
        hints.prepend(QObject::tr("Enter  Select"));
    drawHints(hints);
}

static void menuPanel(Menu &menu, int height) {
    const int width = COLS - 4;
    const bool actions = menu.page == Page::Actions;
    const bool topic = menu.page == Page::Topic;
    const auto tab = actions || topic ? QObject::tr("Keyboard shortcuts") : QObject::tr("Actions");
    appHeader("Tab  " + tab, true);
    if (topic) {
        curs_set(0);
        report(menu.topic, menu.selected, height, menu.title());
    } else {
        curs_set(1);
        const int top = LINES >= 24 ? 2 : 1;
        frame(top, 0, top + height + 1, COLS, menu.title());
        const bool compact = width < 62;
        if (compact && !actions && !menu.items.isEmpty())
            right(top + height + 1, 2, width, " " + menu.items.at(menu.selected).context + " ", A_BOLD);
        const int first = qMax(0, menu.selected - height + 1);
        const int reserved = compact && !actions && !menu.items.isEmpty()
            ? cells(printable(menu.items.at(menu.selected).context)) + 2 : 0;
        ScrollFrame{top, top + height + 1, 0, COLS - 1, 4 + cells(printable(menu.title()))}
            .draw(first, menu.items.size(), true, reserved);
        if (menu.items.isEmpty()) put(top + 1, 2, printable(QObject::tr("No matches")), width);
        for (int i = first; i < first + height && i < menu.items.size(); ++i) {
            const auto &item = menu.items[i];
            const bool active = i == menu.selected;
            const int style = active ? A_REVERSE : A_NORMAL;
            const int row = top + 1 + i - first;
            const int context = actions || compact ? 0 : cells(printable(item.context)) + 2;
            if (active) selectionMarker(row, width);
            const auto key = printable(item.key);
            const int gap = key.empty() ? 0 : compact ? cells(key) + 2 : qMax(17, cells(key) + 2);
            put(row, 4, key, cells(key), active ? style : COLOR_PAIR(3));
            put(row, 4 + gap, printable(item.label), width - context - gap - 2, style);
            if (context) right(row, COLS - 2 - context, context, item.context, active ? style : A_DIM);
        }
        frame(LINES - 4, 0, LINES - 2, COLS);
        if (menu.filter.isEmpty()) put(LINES - 3, 3, printable(QObject::tr("Type to filter")), width - 2);
    }
    QStringList footer{QObject::tr("Esc  Back")};
    if (actions && !menu.items.isEmpty()) footer.prepend(QObject::tr("Enter  Select"));
    drawHints(footer);
    if (!topic) {
        Draft filter;
        filter.set(menu.filter);
        inputLine(LINES - 3, filter, L"/");
    }
}

static int tokenStyle(Terminal::Role role) {
    switch (role) {
    case Terminal::Role::Command: return COLOR_PAIR(3);
    case Terminal::Role::Number: return COLOR_PAIR(2);
    case Terminal::Role::Name: return COLOR_PAIR(5);
    case Terminal::Role::Unit: return COLOR_PAIR(6);
    case Terminal::Role::Invalid: return COLOR_PAIR(4);
    }
    return A_NORMAL;
}

static std::vector<int> draftStyles(const Draft &draft, const Backend &engine, Terminal::Mode mode = Terminal::Mode::Rpn) {
    const auto spans = Terminal::classify(engine, QString::fromStdWString(draft.text), mode);
    std::vector<int> styles(draft.text.size(), A_NORMAL);
    // QString indexes UTF-16 units. The draft indexes Unicode characters,
    // and only the final drawing step counts terminal cells.
    qsizetype span = 0, offset = 0;
    for (size_t i = 0; i < draft.text.size(); ++i) {
        while (span < spans.size() && offset >= spans[span].start + spans[span].length) ++span;
        if (span == spans.size()) break;
        if (offset >= spans[span].start) styles[i] = tokenStyle(spans[span].role);
        offset += draft.text[i] > 0xffff ? 2 : 1;
    }
    return styles;
}

static int draftHeight(const Layout &layout) {
    return qMin(int(layout.rows.size()), qBound(1, LINES - 8, 5));
}

static void drawDraft(const Draft &draft, const Layout &layout, int top, int height,
                      const std::vector<int> &styles, bool question = false) {
    const auto marker = question ? L"?" : wcwidth(L'›') == 1 ? L"›" : L">";
    const int first = qMax(0, layout.current - height + 1);
    for (int i = 0; i < height; ++i) {
        const auto &row = layout.rows[first + i];
        if (i + first == 0) put(top + i, 1, marker, 1, A_BOLD | COLOR_PAIR(3));
        int x = 3;
        for (size_t j = row.begin; j < row.end; ++j) {
            const int n = wcwidth(draft.text[j]);
            int style = styles.empty() ? A_NORMAL : styles[j];
            if (j >= draft.first() && j < draft.last()) style |= A_REVERSE;
            put(top + i, x, draft.text.substr(j, 1), n, style);
            x += n;
        }
    }
    move(top + layout.current - first, 3 + layout.column);
}

bool Screen::freshInput() {
    return !pasting && flushinp() != ERR;
}

bool Screen::pendingInput() const {
    pollfd fd{STDIN_FILENO, POLLIN, 0};
    return pasting || poll(&fd, 1, 0) != 0;
}

static std::vector<PanelRow> consentRows(const Terminal::Llm::QuestionDestination &target, int width) {
    std::vector<PanelRow> rows;
    auto line = [&](const QString &message, int style = A_NORMAL) {
        if (!target.fingerprint.isEmpty() && message == target.fingerprint) {
            // Keep each hexadecimal byte intact, even at the minimum width.
            const int bytes = width >= 47 ? 16 : 8;
            for (int i = 0; i < message.size(); i += 3 * bytes)
                rows.push_back({printable(message.mid(i, 3 * bytes - 1))});
            return;
        }
        const auto text = printable(message);
        size_t start = 0;
        do {
            size_t end = start;
            int used = 0;
            while (end < text.size() && used + wcwidth(text[end]) <= width)
                used += wcwidth(text[end++]);
            if (end < text.size()) {
                const auto space = text.rfind(L' ', end);
                if (space != text.npos && space > start) end = space;
            }
            rows.push_back({text.substr(start, end - start)});
            rows.back().style = style;
            start = end;
            while (start < text.size() && text[start] == L' ') ++start;
        } while (start < text.size());
    };
    auto field = [&](const QString &name, const QString &value, int style = A_NORMAL) {
        const auto label = printable(name);
        const int column = qMax(18, cells(label) + 2);
        // Give long URLs and model names the full width. Never elide the destination.
        if (column + cells(printable(value)) > width) {
            line(name, COLOR_PAIR(3));
            line(value, style);
        } else {
            rows.push_back({label + std::wstring(column - cells(label), L' ') + printable(value)});
            rows.back().labelLength = label.size();
            rows.back().style = style;
        }
    };

    using Terminal::Llm::ConsentStyle;
    auto attributes = [](ConsentStyle style) -> int {
        switch (style) {
        case ConsentStyle::Heading: return A_BOLD;
        case ConsentStyle::Secure: return COLOR_PAIR(2);
        case ConsentStyle::Warning: return COLOR_PAIR(4);
        case ConsentStyle::Cost: return COLOR_PAIR(5);
        default: return A_NORMAL;
        }
    };
    Terminal::Llm::questionPrompt(target,
        [&](const QString &text, ConsentStyle style = ConsentStyle::Plain) {
            line(text, attributes(style));
        },
        [&](const QString &name, const QString &value, ConsentStyle style = ConsentStyle::Plain) {
            field(name, value, attributes(style));
        });
    return rows;
}

Event Screen::storyEvent(const QString &body, const QStringList &footer, int &scroll,
                         const Draft *input, StoryMode mode, const Backend *engine, const QStringList &dimmed,
                         const Answer *feedback, const Terminal::Llm::QuestionDestination *destination) {
    int page = 1;
    bool atEnd = false;
    if (!pasting) {
        erase();
        track(!small(), true);
        curs_set(input && !small() ? 1 : 0);
        if (small()) resizeNotice();
        else {
            const int width = COLS - 4;
            const auto layout = input && !destination ? input->layout(draftWidth()) : Layout{};
            // Share the divider on short screens. Reserve a scrollable row
            // even for a wrapped RPN draft at the 40 × 10 minimum.
            const int panelTop = feedback ? (LINES < 13 ? 3 : 4) : 1;
            const int bottom = LINES - (feedback ? 2 : 3);
            const int lines = destination ? 1 : input ? qMin(draftHeight(layout), bottom - panelTop - 4) : 0;
            // Share the input border so the consent prompt fits at 80 × 24.
            const int panelBottom = destination ? LINES - lines - 3 : bottom - (input ? lines + 2 : 0);
            const int height = panelBottom - panelTop - 1;
            page = height;
            std::vector<PanelRow> rows;
            if (destination) rows = consentRows(*destination, width);
            else for (const auto &line : body.split('\n')) {
                const auto text = printable(line);
                const bool dim = dimmed.contains(line);
                const Terminal::AskRowStyle style(mode == StoryMode::Setup ? line : QString{});
                size_t start = 0;
                do {
                    size_t end = start;
                    int used = 0;
                    while (end < text.size() && used + wcwidth(text[end]) <= width)
                        used += wcwidth(text[end++]);
                    rows.push_back({text.substr(start, end - start)});
                    rows.back().dim = dim;
                    if (mode == StoryMode::Setup) rows.back().decorate(style, start);
                    start = end;
                } while (start < text.size());
            }
            const int last = qMax(0, int(rows.size()) - height);
            scroll = qBound(0, scroll, last);
            atEnd = scroll == last;
            const bool diagnostic = mode == StoryMode::Diagnostic ||
                                    (destination && (!destination->diagnosticCommand.isEmpty() || !destination->fingerprint.isEmpty()));
            const auto warning = diagnostic ? std::wstring{} :
                printable(QObject::tr("AI MAY MAKE MISTAKES - CHECK RESULTS"));
            // Move /ask to the app header when the warning needs the full border.
            const bool compact = !diagnostic && cells(warning) + 12 > COLS;
            appHeader(compact ? "/ask" : QString());
            frame(1, 0, feedback ? 3 : panelBottom, COLS, diagnostic ? "/llm" : compact ? "" : "/ask");
            int titleEnd = 8;
            if (!diagnostic) {
                const int column = compact ? (COLS - cells(warning)) / 2 : 10;
                const auto label = L" " + warning + L" ";
                put(1, column - 1, label, COLS - column, COLOR_PAIR(4));
                titleEnd = column + cells(warning) + 1;
            }
            if (feedback) {
                const auto label = printable(QObject::tr("Answer:") + " ");
                put(2, 2, label, width, A_BOLD);
                const int col = 2 + cells(label);
                const auto style = A_BOLD | COLOR_PAIR(feedback->valid ? 2 : 4) |
                                   (feedback->emphasized ? A_REVERSE : A_NORMAL);
                const auto message = (feedback->valid ? "✓ " : "✗ ") + feedback->message;
                const auto text = printable(message);
                const int available = COLS - col - 2;
                if (cells(text) > available)
                    right(2, col, available, message, style);
                else
                    put(2, col, text, available, style);

                const auto title = QObject::tr("Evaluation Result");
                frame(panelTop, 0, panelBottom, COLS, title);
                titleEnd = 4 + cells(printable(title));
            }
            if (input) {
                frame(LINES - lines - 3, 0, LINES - 2, COLS, feedback ? "RPN" : QString());
                if (destination && wcwidth(L'├') == 1) {
                    put(panelBottom, 0, L"├", 1, A_DIM);
                    put(panelBottom, COLS - 1, L"┤", 1, A_DIM);
                }
            }
            ScrollFrame{panelTop, panelBottom, 0, COLS - 1, titleEnd}.draw(scroll, rows.size());
            for (int i = 0; i < height && i + scroll < int(rows.size()); ++i)
                rows[i + scroll].draw(panelTop + 1 + i, 2, width);
            if (destination && !atEnd)
                drawHints({"↓  " + QObject::tr("Scroll to answer"), "Esc  " + QObject::tr("Cancel")});
            else drawHints(footer);
            if (destination && input) inputLine(LINES - 3, *input, L"[y/N/always]?");
            else if (input) {
                const bool color = (mode == StoryMode::Edit || mode == StoryMode::Setup) && engine && highlightInput;
                const int top = LINES - lines - 2;
                drawDraft(*input, layout, top, lines, color ? draftStyles(*input, *engine) : std::vector<int>{},
                          mode == StoryMode::Normal || mode == StoryMode::Edit);
            }
        }
        if (refresh() == ERR) return {Key::Error};
    }
    auto event = next(mode == StoryMode::Waiting || mode == StoryMode::Diagnostic ? 25 : 75);
    if (event.key == Key::WheelUp || event.key == Key::WheelDown) {
        scroll = qMax(0, scroll + (event.key == Key::WheelUp ? -1 : 1));
        return {Key::Idle};
    }
    // Wrapped private drafts use arrows for cursor movement and page keys for the panel.
    if (input && mode == StoryMode::Normal && (event.key == Key::Up || event.key == Key::Down))
        return small() ? Event{Key::Idle} : event;
    switch (event.key) {
    case Key::Error: case Key::Close: stopping = 1; return {Key::Cancel};
    case Key::Interrupt: case Key::Quit: case Key::Escape: return {Key::Cancel};
    case Key::Home: if (!input) scroll = 0; break;
    case Key::End: if (!input) scroll = INT_MAX; break;
    case Key::Up: case Key::PageUp:
        scroll = qMax(0, scroll - (event.key == Key::Up ? 1 : page));
        break;
    case Key::Down: case Key::PageDown:
        scroll += event.key == Key::Down ? 1 : page;
        break;
    default: break;
    }
    // Require the destination and warning to have scrolled into view.
    if (mode == StoryMode::Consent && !atEnd && (event.key == Key::Text || event.key == Key::Enter)) return {Key::Idle};
    return small() ? Event{Key::Idle} : event;
}

static QString commandLabel(const QString &command) {
    if (command == "/") return QObject::tr("Division");
    if (command == "/ask") return askHelp().note;
    if (command == "/llm") return QObject::tr("Inspect model settings and session usage.");
    if (command == "/config") return QObject::tr("Manage terminal preferences.");
    if (command == "/mode") return commandHelp(command).note;
    if (command == "/full") return QObject::tr("Show stored precision");
    if (command == "/help") return QObject::tr("Browse help");
    if (command == "/history") return QObject::tr("Command history");
    if (command == "/quit") return QObject::tr("Quit");
    if (command == "/results") return QObject::tr("Saved results");
    if (command == "/import" || command == "/export") return commandHelp(command).note;
    if (command == "/run") return QObject::tr("Run a script");
    if (command == "/session") return QObject::tr("Manage sessions");
    if (command == "/show") return QObject::tr("Show the multiline draft.");
    if (command == "/back") return QObject::tr("Remove the last draft line.");
    if (command == "/cancel") return QObject::tr("Discard the multiline draft.");
    return {};
}

int Screen::sourceWidth() const { return COLS - 10; }

static void drawSource(SourceView &source, const Backend &engine, bool highlight, int width) {
    const bool testing = !source.test.isEmpty();
    const int divider = testing && COLS >= 90 ? COLS * 3 / 5 : 0;
    if (testing) {
        report(source.test, source.scroll, LINES - 4, QObject::tr("Test stack"), false, divider);
        curs_set(0);
        drawHints({QObject::tr("Esc  Back"), "↑ ↓"});
        if (!divider) return;
        width = divider - 10;
    }
    const auto &buffer = source.buffer;
    const auto layout = buffer.layout(width);
    const auto styles = highlight ? draftStyles(buffer, engine) : std::vector<int>{};
    const int height = LINES - 4;
    const int first = qMax(0, layout.current - height + 1);
    const auto [open, close] = source.delimiters();
    const auto title = (source.paused ? QObject::tr("Debug") : source.editing ? QObject::tr("Edit") : QObject::tr("Programs")) +
          "  ·  " + source.name + (source.dirty() ? " *" : "");
    frame(0, 0, LINES - 3, width + 10, title);
    ScrollFrame{0, LINES - 3, 0, width + 9, 4 + cells(printable(title))}.draw(first, layout.rows.size());
    for (int i = first; i < int(layout.rows.size()) && i < first + height; ++i) {
        const auto &row = layout.rows[i];
        const int y = i - first + 1;
        if (!i || layout.rows[i-1].line != row.line)
            right(y, 1, 5, QString::number(row.line), i == layout.current ? COLOR_PAIR(3) | A_BOLD : A_DIM);
        if (source.breaks.contains(row.line) && (!i || layout.rows[i-1].line != row.line))
            put(y, 1, L"●", 1, COLOR_PAIR(4) | A_BOLD);
        if (source.pc >= row.begin && source.pc < row.end)
            put(y, 6, L"›", 1, COLOR_PAIR(3) | A_BOLD);
        int x = 8;
        for (auto j = row.begin; j < row.end; ++j) {
            const int n = wcwidth(buffer.text[j]);
            int style = styles.empty() ? A_NORMAL : styles[j];
            if (j == open || j == close || (j && ((j-1 == open && buffer.text[open] == '<') ||
                                                 (j-1 == close && buffer.text[close] == '>'))))
                style |= A_BOLD | A_UNDERLINE;
            if (j >= buffer.first() && j < buffer.last()) style |= A_REVERSE;
            if (j >= source.pc && j < source.pcEnd) style = COLOR_PAIR(3) | A_REVERSE | A_BOLD;
            put(y, x, buffer.text.substr(j, 1), n, style);
            x += n;
        }
    }
    if (testing) return;
    put(LINES - 2, 2, printable(source.status), COLS - 4, A_BOLD);
    curs_set(source.editing);
    if (source.paused) {
        drawHints({"S  " + QObject::tr("Step"), "N  " + QObject::tr("Over"), "O  " + QObject::tr("Out"),
                   "C  " + QObject::tr("Continue"), "Esc  " + QObject::tr("Stop"), "B  " + QObject::tr("Breakpoint")});
    } else if (source.editing) {
        drawHints({"Ctrl+O  " + QObject::tr("Save"), "Ctrl+R  " + QObject::tr("Run copy"), "Ctrl+T  " + QObject::tr("Debug"), "Ctrl+B  " + QObject::tr("Breakpoint"), "Tab  " + QObject::tr("Indent"), QObject::tr("Esc  Back")});
        move(1 + layout.current - first, 8 + layout.column);
    } else drawHints({"R  " + QObject::tr("Run saved"), "E  " + QObject::tr("Edit"), "Ctrl+T  " + QObject::tr("Debug"), "Ctrl+R  " + QObject::tr("Run copy"), "Ctrl+B  " + QObject::tr("Breakpoint"), QObject::tr("Esc  Back")});
}

Event Screen::questionEvent(View &view, Draft &input, const Backend &engine, bool retrieval) {
    // The command belongs to the display only. Selection, undo and cuts
    // stay inside the private question, even at the start of the line.
    const std::wstring_view prefix = retrieval ? L"/llm retrieval test " : L"/ask ";
    Draft display;
    display.text = prefix;
    display.text += input.text;
    display.cursor = prefix.size() + input.cursor;
    if (input.anchor != std::wstring::npos) display.anchor = prefix.size() + input.anchor;
    if (!draw(view, display, engine, true)) return {Key::Cancel};
    auto event = next();
    switch (event.key) {
    case Key::Error: case Key::Close: stopping = 1; return {Key::Cancel};
    case Key::Interrupt: case Key::Quit: case Key::Escape: return {Key::Cancel};
    case Key::Up: case Key::Down:
        if (!small() && display.vertical(draftWidth(), event.key == Key::Up ? -1 : 1))
            input.moveTo(std::max(display.cursor, prefix.size()) - prefix.size());
        return {Key::Idle};
    default: return small() ? Event{Key::Idle} : event;
    }
}

bool Screen::draw(View &view, const Draft &draft, const Backend &engine, bool question) {
    if (pasting) return true;
    track(!question && !small() && !(view.inspector && !view.inspector->plain.isEmpty()));
    erase();
    if (small()) {
        curs_set(0);
        resizeNotice(printable(question || view.source || view.grid ? QString() : draft.text.empty() ?
            QObject::tr("Ctrl+D  Quit") : QObject::tr("Ctrl+U  Clear")));
        return finish();
    }
    if (view.grid) {
        auto &g = *view.grid;
        QStringList values;
        for (const auto &line : std::as_const(g.values)) values += line;
        drawGrid(values, g.width(), g, 0, LINES - 6,
                 g.title + QString("  ·  %1 × %2").arg(g.height()).arg(g.width()));
        if (!g.error.isEmpty()) put(LINES - 5, 2, printable(g.error), COLS - 4, COLOR_PAIR(4));
        else if (!g.editor) {
            QStringList hints;
            if (!g.vector) hints << "r  " + QObject::tr("+ Row") << "R  " + QObject::tr("− Row");
            hints << "c  " + QObject::tr("+ Col") << "C  " + QObject::tr("− Col");
            drawHints(hints, LINES - 5);
        }
        frame(LINES - 4, 0, LINES - 2, COLS, QString());
        const auto marker = QString("[%1,%2]").arg(g.row + 1).arg(g.column + 1).toStdWString();
        curs_set(bool(g.editor));
        if (g.editor) {
            drawHints({"Enter  " + QObject::tr("Apply"), "Esc  " + QObject::tr("Cancel"),
                       "Ctrl+O  " + QObject::tr("Save")});
            inputLine(LINES - 3, *g.editor, marker);
        } else {
            put(LINES - 3, 2, marker, 12, COLOR_PAIR(3));
            put(LINES - 3, 3 + cells(marker), printable(g.cell()), COLS - 5 - cells(marker));
            drawHints({"Enter  " + QObject::tr("Edit"), "Ctrl+O  " + QObject::tr("Save"),
                       "Esc  " + QObject::tr("Cancel"), "z  " + QObject::tr("Resize"),
                       "Tab  " + QObject::tr("Next cell")});
        }
        return finish();
    }
    if (view.source) {
        drawSource(*view.source, engine, highlightInput, sourceWidth());
        return finish();
    }
    if (!view.inspector && !view.panel.id.isEmpty()) {
        calculatorPanel(view.panel, panelHeight(view.panel.isBrowser()));
        return finish();
    }
    if (view.menu.page != Page::None) {
        menuPanel(view.menu, pageSize(view.menu.page));
        return finish();
    }
    const int width = COLS - 2;
    appHeader(view.session);
    if (view.inspector) {
        curs_set(0);
        auto &selection = *view.inspector;
        if (!selection.plain.isEmpty()) {
            report(selection.plain.split('\n'), selection.scroll, pageSize(Page::None), {});
            drawHints({QObject::tr("Esc  Back"), QObject::tr("Clipboard unavailable")});
            return finish();
        }
        if (!selection.array.isEmpty()) {
            const int detail = qMin(5, LINES - 8);
            arrayPanel(selection.array, view, selection, 1, LINES - detail - 4);
            const auto cell = selection.cell();
            const auto fraction = cell.value("fraction").toString();
            QStringList lines;
            if (!fraction.isEmpty()) lines << QObject::tr("Fraction") + "  " + fraction;
            lines << cell.value("decimal").toString();
            report(lines, selection.scroll, detail, QObject::tr("Cell %1").arg(cell.value("coordinate").toString()));
            const auto copy = selection.array.contains("matrix") ? QObject::tr("Copy matrix") : QObject::tr("Copy vector");
            drawHints({QObject::tr("Esc  Back"), "Y  " + QObject::tr("Copy cell"), "A  " + copy,
                       "T  " + QObject::tr("Copy as table"), "↑↓←→", "PgUp/PgDn"});
            return finish();
        }
        if (selection.expanded) {
            const bool result = !selection.result.isEmpty();
            const auto fields = result ? selection.result : engine.inspectLevel(selection.level);
            QStringList lines{valueType(fields, view)};
            if (fields.contains("unit")) lines << QObject::tr("Unit") + "  " + fields.value("unit").toString();
            if (result) lines << "" << selection.expression;
            else lines << "" << QObject::tr("Displayed") << view.stack.at(view.stack.size() - selection.level);
            lines << "" << QObject::tr("Stored") << fields.value("literal").toString();
            if (fields.contains("fraction"))
                lines << "" << QObject::tr("Decimal value") << fields.value("decimal").toString();
            report(lines, selection.scroll, pageSize(Page::None),
                   !selection.caption.isEmpty() ? selection.caption : result ? QObject::tr("Results") : QObject::tr("Level %1").arg(selection.level));
        } else stackPanel(view, view.stack.isEmpty() ? pageSize(Page::None) : stackPageSize(), engine);
        if (!selection.error.isEmpty())
            put(LINES - 1, 1, printable(selection.error), width, COLOR_PAIR(4));
        else if (!selection.result.isEmpty()) drawHints({QObject::tr("Esc  Back"), "Y  " + QObject::tr("Copy")});
        else if (view.stack.isEmpty()) drawHints({QObject::tr("Esc  Back")});
        else drawHints({QObject::tr("Esc  Back"), selection.expanded ? QObject::tr("Space  Stack") : QObject::tr("Space  Inspect"),
                        "Y  " + QObject::tr("Copy"), "Enter  pick", "R  roll", "D  " + QObject::tr("Delete")});
        return finish();
    }
    if (!view.report.isEmpty()) {
        curs_set(0);
        report(view.report, view.scroll, pageSize(Page::None), view.reportTitle, false, 0, view.reportScheme);
        if (reportHints.isEmpty()) reportHints = hints(false, true);
        drawHints(reportHints);
        return finish();
    }
    const bool boxed = view.frozen.isEmpty() || LINES >= 14;
    const auto layout = draft.layout(draftWidth());
    const int height = view.search || !view.frozen.isEmpty() ? 1 : draftHeight(layout);
    const int top = LINES - height - 1 - int(boxed);
    const int choices = qMin(int(view.candidates.size()), qBound(1, top - 8, view.palette == View::Commands ? 13 : view.palette ? 9 : 5));
    const int extra = view.search ? qMin(3, LINES - 10) : 0;
    const int last = top - 2 - (view.search ? extra + int(boxed) : choices) - int(LINES >= 24);
    curs_set(1);
    if (view.frozen.isEmpty()) workspace(view, last);
    else if (view.mask & 2) {
        // A frozen stack area replaces normal output until the next submission.
        if (last < 7) erase();
        panel(view.frozen, qMax(0, (last - 5) / 2), last >= 9);
    } else {
        workspace(view, last);
        panel(view.frozen, 2, last >= 7, 2);
    }
    if (view.search) {
        const auto &search = *view.search;
        if (boxed) frame(top - 2 - extra, 0, top + 1, COLS, QObject::tr("History"));
        const auto line = search.index < 0 ? QObject::tr("No matches") : search.label;
        auto text = printable(line);
        for (int row = top - 1 - extra; row < top; ++row) {
            size_t end = 0;
            int used = 0;
            while (end < text.size() && used + wcwidth(text[end]) <= width - 2)
                used += wcwidth(text[end++]);
            put(row, 2, text.substr(0, end), width - 2, A_REVERSE);
            text.erase(0, end);
        }
        QStringList hints{QObject::tr("Esc  Back")};
        if (search.index >= 0) hints.prepend(QObject::tr("Enter  Review"));
        drawHints(hints);
        inputLine(top, search.query, L"Ctrl+R");
        return finish();
    }
    auto &cached = draft.text.empty() ? promptHints : editingHints;
    if (!choices && cached.isEmpty()) cached = hints(!draft.text.empty(), false);
    auto footer = choices ? QStringList{QObject::tr("Enter  Select"), QObject::tr("Esc  Back")} : cached;
    if (view.palette) {
        footer = QStringList{view.submitPalette ? "Enter  " + QObject::tr("Run") : QObject::tr("Enter  Select"),
                             QObject::tr("Esc  Back"), "Tab  " + QObject::tr("Complete word")};
    }
    if (question) footer = QStringList{QObject::tr("Enter  Submit"), "Esc  " + QObject::tr("Cancel")};
    else if (!choices && draft.text.empty()) {
        if (view.stack.isEmpty()) footer.removeFirst();
        else footer[0] = "Enter  " + QObject::tr("Duplicate X");
    } else if (view.review && !choices) footer[0] = QObject::tr("Enter  Submit");
    drawHints(footer);
    // Resolve repeated names such as "test" against the active submenu.
    const auto modelMenu = view.palette == View::ModelCommands
        ? QString::fromWCharArray(draft.text.data(), draft.cursor).section(' ', 0, -2).simplified()
        : QString{};
    if (boxed) {
        const auto title = view.palette >= View::ConfigCommands ? QObject::tr("Settings")
                         : !modelMenu.isEmpty() ? modelMenu
                         : view.palette == View::Sessions ? QObject::tr("Sessions")
                         : view.palette == View::SessionCommands ? QObject::tr("Session commands")
                         : view.palette == View::EntryModes ? QObject::tr("Entry modes")
                         : view.palette == View::FullTargets ? QObject::tr("Full precision")
                         : view.palette == View::HelpTopics ? QObject::tr("Help topics")
                         : view.palette == View::Files || view.palette == View::Transfer ? QObject::tr("Files")
                         : view.palette == View::Commands ? QObject::tr("Commands")
                         : choices ? QObject::tr("Complete word") : QString();
        frame(top - 1 - choices, 0, top + height, COLS, title);
    }
    if (choices) {
        const int first = qMin(view.candidate, int(view.candidates.size()) - choices);
        for (int i = 0; i < choices; ++i) {
            const int row = top - choices + i;
            const bool selected = view.candidate == first + i;
            const int style = selected ? A_REVERSE : A_NORMAL;
            const auto marker = selected ? (wcwidth(L'›') == 1 ? L"› " : L"> ") : L"  ";
            put(row, 2, marker, 2, style);
            const auto &candidate = view.candidates[first + i];
            const auto name = printable(candidate);
            const bool help = view.palette == View::HelpTopics;
            const bool setting = view.palette == View::ConfigKeys || view.palette == View::ConfigSet;
            const bool mode = view.palette == View::EntryModes;
            const bool describe = mode || setting || help || !modelMenu.isEmpty() || view.palette == View::Commands;
            const int column = qMax(mode ? 9 : 15, 6 + cells(name));
            put(row, 4, name, width - 4, style);
            if (describe && column < width - 1) {
                const auto summary = mode ? Terminal::modeDescription(candidate)
                                   : setting ? Terminal::Config::registry().value(candidate).range
                                   : help ? topicSummary(engine, candidate)
                                   : !modelMenu.isEmpty() ? Terminal::modelCommandLabel(modelMenu + " " + candidate)
                                   : commandLabel(candidate);
                put(row, column, printable(summary), width - column - 1, selected ? style : A_DIM);
            }
        }
        const auto count = QString("%1/%2").arg(view.candidate + 1).arg(view.candidates.size());
        if (view.palette && boxed) right(top - choices - 1, width - 11, 11, " " + count + " ");
        else right(top - 1, width - 9, 9, count);
    } else if (!view.message.isEmpty()) {
        const auto label = QObject::tr("Test Result:") + " ";
        if (view.message.startsWith(label)) {
            const auto prefix = printable(" " + label);
            put(top - 1, 2, prefix, width - 2, A_BOLD);
            const auto result = view.message.mid(label.size());
            put(top - 1, 2 + cells(prefix), printable(result + " "), width - 2 - cells(prefix),
                COLOR_PAIR(result == Terminal::solverTestAnswer ? 2 : 4));
        } else put(top - 1, 2, printable(" " + view.message + " "), width - 2, COLOR_PAIR(4));
    }
    if (!choices && layout.rows.back().line > 1 && view.message.isEmpty())
        right(top - 1, 2, width - 2, " " + QObject::tr("Line %1").arg(layout.rows[layout.current].line) + " ");
    std::vector<int> styles;
    if (highlightInput && question) {
        // Only the fixed slash command is syntax. Never tokenize the private draft.
        styles.resize(draft.text.size(), A_NORMAL);
        std::fill_n(styles.begin(), std::min(draft.text.find(L' '), styles.size()), tokenStyle(Terminal::Role::Command));
    } else if (highlightInput) styles = draftStyles(draft, engine, view.notation);
    drawDraft(draft, layout, top, height, styles);
    return finish();
}
}
