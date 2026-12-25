#include "tuiscreen.h"
#include "terminalinput.h"
#include <QObject>
#include <QProcess>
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
    // ncurses has no bracketed paste mode. Keep native mouse selection.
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
    terminal = newterm(nullptr, stdout, stdin);
    if (!terminal) return false;
    if (!tigetstr("cup") || !tigetstr("smcup") || !tigetstr("rmcup") ||
        cbreak() == ERR || noecho() == ERR || nonl() == ERR || keypad(stdscr, true) == ERR)
        return false;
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
    for (const char *sequence : {"\033m", "\033p", "\033s"})
        define_key(sequence, KEY_MAX + 3);
    define_key("\033[1;5D", KEY_MAX + 4);
    define_key("\033[1;5C", KEY_MAX + 5);
    define_key("\033[1;2D", KEY_SLEFT);
    define_key("\033[1;2C", KEY_SRIGHT);
    define_key("\033[13;2u", KEY_MAX + 6);
    define_key("\033[27;2;13~", KEY_MAX + 6);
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

Event Screen::next(int timeout) {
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
        return {Key::Interrupt};
    }
    wtimeout(stdscr, timeout);
    wint_t c = 0;
    const int status = get_wch(&c);
    if (status == ERR) {
        pollfd fd{STDIN_FILENO, POLLIN, 0};
        if (poll(&fd, 1, 0) > 0 && (fd.revents & (POLLHUP | POLLERR | POLLNVAL))) return {Key::Close};
        return {Key::Idle};
    }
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
        case KEY_MAX + 6: return {Key::Newline};
        case KEY_ENTER: return {Key::Enter};
        case KEY_BACKSPACE: return {Key::Backspace};
        case KEY_DC: return {Key::Delete};
        case KEY_F(1): return {Key::Help};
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
        else if (c == '\t') pasted += L' ';
        return {Key::Idle};
    }
    if (!pasting) {
        switch (c) {
        case '\n': case '\r': return {Key::Enter};
        case 4: case 17: return {Key::Quit};
        case 8: case 127: return {Key::Backspace};
        case 12: clearok(stdscr, true); return {Key::Redraw};
        case 1: return {Key::Home};
        case 5: return {Key::End};
        case 15: return {Key::Actions};
        case 9: return {Key::Tab};
        case 18: return {Key::Search};
        case 16: return {Key::Previous};
        case 14: return {Key::Next};
        case 27: return {Key::Escape};
        case 7: return {Key::External};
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

int Screen::pageSize() const {
    return qMax(1, LINES - 6);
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
    put(row, col + width - used - 3, L"...", 3);
    put(row, col + width - used, text.substr(start), used, style);
}

void inputLine(int row, const Draft &draft, const std::wstring &marker) {
    const int col = cells(marker) + 2;
    const int width = COLS - col - 1;
    put(row, 1, marker, col - 2, A_BOLD | COLOR_PAIR(3));
    size_t start = draft.cursor;
    int left = 0;
    while (start && left + wcwidth(draft.text[start - 1]) < width)
        left += wcwidth(draft.text[--start]);
    int x = col;
    for (size_t i = start; i < draft.text.size(); ++i) {
        const int n = wcwidth(draft.text[i]);
        if (x + n >= COLS) break;
        put(row, x, draft.text.substr(i, 1), n, i >= draft.first() && i < draft.last() ? A_REVERSE : A_NORMAL);
        x += n;
    }
    move(row, col + left);
}

// Seven lines of 22 cells. On short terminals omit the horizontal border
// before taking space from the LCD or the response field.
void panel(const QStringList &lines, int top, bool border, int count = 7) {
    const int col = (COLS - 24) / 2;
    const int style = COLOR_PAIR(3);
    if (border) {
        put(top - 1, col, L"+----------------------+", 24, style);
        put(top + count, col, L"+----------------------+", 24, style);
    }
    for (int i = 0; i < count; ++i) {
        put(top + i, col, L"|                      |", 24, style);
        put(top + i, col + 1, printable(lines.value(i)), 22);
    }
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

void indicators(const View &view, int row, int width) {
    // The longest fields are GRAD, DEC and 64 bit.
    const auto text = printable(QString(" %1  %2  %3 ")
                                    .arg(view.angle, -4).arg(view.base, -3)
                                    .arg(view.wordSize, 6));
    put(row, width - 2 - cells(text), text, cells(text), A_BOLD | COLOR_PAIR(3));
}

void workspace(const View &view, int last) {
    const int gap = LINES >= 24 ? 1 : 0;
    const int top = view.frozen.isEmpty() ? 1 + gap : 4;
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

void report(const QStringList &lines, int &scroll, int height) {
    // Wrap the original strings afresh on resize. Never feed display text back to the engine.
    const int width = COLS - 2;
    std::vector<std::wstring> rows;
    for (const auto &line : lines) {
        const auto text = printable(line);
        size_t start = 0;
        do {
            int used = 0;
            size_t end = start;
            while (end < text.size() && used + wcwidth(text[end]) <= width)
                used += wcwidth(text[end++]);
            rows.push_back(text.substr(start, end - start));
            start = end;
        } while (start < text.size());
    }
    scroll = qBound(0, scroll, qMax(0, int(rows.size()) - height));
    for (int row = 0; row < height && row + scroll < int(rows.size()); ++row) {
        put(row + 2, 1, rows[row + scroll], width);
    }
}
}

bool Screen::program(const Backend::ProgramDisplay &lcd, const QString &prompt,
                     const Draft *answer, bool overwrite) {
    if (pasting) return true;
    erase();
    curs_set(answer && !small() ? (overwrite ? 2 : 1) : 0);
    if (small()) {
        put(0, 0, printable(QObject::tr("Resize to 40 x 10")), COLS, A_BOLD);
    } else {
        const int top = lcd.active ? qMax(0, (LINES - 10) / 2) : 0;
        if (lcd.active) panel(lcd.lines, top, LINES >= 12);
        const int row = lcd.active ? top + (LINES >= 12 ? 8 : 7) : 1;
        const int width = COLS - 2;
        auto text = printable(prompt);
        int y = row;
        while (!text.empty() && y <= LINES - (answer ? 3 : 2)) {
            size_t end = 0;
            int used = 0;
            while (end < text.size() && used + wcwidth(text[end]) <= width)
                used += wcwidth(text[end++]);
            put(y++, 1, text.substr(0, end), width, A_BOLD);
            text.erase(0, end);
        }
        put(LINES - 1, 1, printable(QObject::tr("Ctrl+G  Cancel")), width, COLOR_PAIR(3));
        if (answer) inputLine(LINES - 2, *answer, overwrite ? L"_" : L">");
    }
    return refresh() != ERR;
}

bool Screen::runEditor(const QString &executable, const QStringList &arguments) {
    QProcess editor;
    editor.setProcessChannelMode(QProcess::ForwardedChannels);
    editor.setInputChannelMode(QProcess::ForwardedInputChannel);
    pasteMode(false);
    curs_set(1);
    const bool released = endwin() == OK;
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
    clearok(stdscr, true);
}

bool Screen::ask(const QString &message, QString &answer) {
    Draft response;
    bool redraw = true;
    while (true) {
        if (redraw && !program({}, message, &response, false)) return false;
        auto event = next();
        redraw = event.key != Key::Idle;
        if (event.key == Key::Close || event.key == Key::Error) {
            stopping = 1;
            return false;
        }
        if (event.key == Key::Escape || event.key == Key::Interrupt || event.key == Key::External || event.key == Key::Quit) return false;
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

bool Screen::confirm(const QString &message) {
    QString answer;
    return ask(message, answer) && (answer.toLower() == "y" || answer.toLower() == "yes");
}

static void menuPanel(Menu &menu, int height) {
    const int width = COLS - 2;
    const bool actions = menu.page == Page::Actions;
    const bool topic = menu.page == Page::Topic;
    const auto tab = actions || topic ? QObject::tr("Keyboard shortcuts") : QObject::tr("Actions");
    const auto title = printable(menu.title());
    put(0, 1, title, width, A_BOLD | COLOR_PAIR(1));
    right(0, cells(title) + 3, width - cells(title) - 2, "Tab  " + tab, COLOR_PAIR(3));
    mvhline(1, 1, '-', width);
    if (topic) {
        curs_set(0);
        report(menu.topic, menu.selected, height);
    } else {
        curs_set(1);
        const int first = qMax(0, menu.selected - height + 1);
        if (menu.items.isEmpty()) put(2, 1, printable(QObject::tr("No matches")), width);
        for (int i = first; i < first + height && i < menu.items.size(); ++i) {
            const auto &item = menu.items[i];
            const bool active = i == menu.selected;
            const auto label = (active ? "> " : "  ") + item.hint();
            const int style = active ? A_REVERSE : A_NORMAL;
            const int row = i - first + 2;
            const int context = actions ? 0 : cells(printable(item.context)) + 2;
            if (active) mvhline(row, 1, ' ' | A_REVERSE, width);
            put(row, 1, printable(label), width - context, style);
            if (context) right(row, COLS - 1 - context, context, item.context, style);
        }
        mvhline(LINES - 4, 1, '-', width);
        if (menu.filter.isEmpty()) put(LINES - 2, 3, printable(QObject::tr("Type to filter")), width - 2);
    }
    auto footer = QObject::tr("Esc  Back");
    if (actions) footer = QObject::tr("Enter  Select") + "   " + footer;
    put(LINES - 1, 1, printable(footer), width, A_BOLD);
    if (!topic) {
        Draft filter;
        filter.set(menu.filter);
        inputLine(LINES - 2, filter, L"/");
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

static std::vector<int> draftStyles(const Draft &draft, const Backend &engine) {
    const auto spans = Terminal::classify(engine, QString::fromStdWString(draft.text));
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

bool Screen::draw(View &view, const Draft &draft, const Backend &engine) {
    if (pasting) return true;
    erase();
    const auto edit = printable(draft.text.empty() ?
        QObject::tr("Ctrl+D  Quit") : QObject::tr("Ctrl+U  Clear"));
    if (small()) {
        curs_set(0);
        put(0, 0, printable(QObject::tr("Resize to 40 x 10")), COLS, A_BOLD);
        if (LINES > 1) put(1, 0, edit, COLS);
        return refresh() != ERR;
    }
    if (view.menu.page != Page::None) {
        menuPanel(view.menu, pageSize());
        return refresh() != ERR;
    }
    const int width = COLS - 2;
    put(0, 1, L"OmaRPN", 6, A_BOLD | COLOR_PAIR(1));
    put(0, 9, printable(view.session), width - 8, A_BOLD);
    const bool boxed = !view.search && view.report.isEmpty() && (view.frozen.isEmpty() || LINES >= 14);
    if (!view.report.isEmpty()) mvhline(1, 1, '-', width);
    const auto layout = draft.layout(draftWidth());
    const int height = view.search || !view.report.isEmpty() || !view.frozen.isEmpty() ? 1 :
        qMin(int(layout.rows.size()), qBound(1, LINES - 8, 5));
    const int top = LINES - height - 1 - int(boxed);
    const int choices = qMin(int(view.candidates.size()), qBound(1, top - 8, 5));
    const int extra = view.search ? qMin(3, LINES - 10) : 0;
    const int last = top - 2 - (view.search ? extra : choices) - int(LINES >= 24);
    if (!view.report.isEmpty()) {
        curs_set(0);
        report(view.report, view.scroll, pageSize());
    } else {
        curs_set(1);
        if (view.frozen.isEmpty()) workspace(view, last);
        else if (view.mask & 2) {
            // A frozen stack area replaces normal output until the next submission.
            if (last < 7) erase();
            panel(view.frozen, qMax(0, (last - 5) / 2), last >= 9);
        } else {
            workspace(view, last);
            panel(view.frozen, 2, false, 2);
        }
    }
    int col = 1;
    if (view.search) {
        const auto &search = *view.search;
        const auto line = search.index < 0 ? QObject::tr("No matches") : search.match;
        auto text = printable(line);
        for (int row = top - 1 - extra; row < top; ++row) {
            mvhline(row, 1, ' ', width);
            size_t end = 0;
            int used = 0;
            while (end < text.size() && used + wcwidth(text[end]) <= width)
                used += wcwidth(text[end++]);
            put(row, 1, text.substr(0, end), width, A_REVERSE);
            text.erase(0, end);
        }
        const auto footer = QObject::tr("Enter  Review") + "   " + QObject::tr("Esc  Back");
        put(LINES - 1, 1, printable(footer), width, A_BOLD);
        inputLine(top, search.query, L"Ctrl+R");
        return refresh() != ERR;
    }
    auto footer = choices ? QStringList{QObject::tr("Enter  Select"), QObject::tr("Esc  Back")}
                                : hints(!draft.text.empty(), !view.report.isEmpty());
    if (view.review && !choices && view.report.isEmpty()) footer[0] = QObject::tr("Enter  Submit");
    for (const auto &hint : footer) {
        const auto label = printable(hint);
        if (col + cells(label) > COLS - 1) break;
        put(LINES - 1, col, label, cells(label), A_BOLD);
        col += cells(label) + 3;
    }
    if (boxed) frame(top - 1, 0, top + height, COLS);
    else if (!view.report.isEmpty()) mvhline(top - 2, 1, '-', width);
    if (choices) {
        const int first = qMin(view.candidate, int(view.candidates.size()) - choices);
        for (int i = 0; i < choices; ++i) {
            const int row = top - int(boxed) - choices + i;
            const bool selected = view.candidate == first + i;
            mvhline(row, 1, ' ', width);
            put(row, 1, printable((selected ? "> " : "  ") + view.candidates[first + i]), width - 10,
                selected ? A_REVERSE : A_NORMAL);
        }
        right(top - 1 - int(boxed), width - 8, 9, QString("%1/%2").arg(view.candidate + 1).arg(view.candidates.size()));
    } else if (!view.message.isEmpty()) {
        put(top - 1, 2, printable(" " + view.message + " "), width - 2, COLOR_PAIR(4));
    }
    if (view.report.isEmpty()) {
        if (!choices && layout.rows.back().line > 1 && view.message.isEmpty())
            right(top - 1, 2, width - 2, " " + QObject::tr("Line %1").arg(layout.rows[layout.current].line) + " ");
        const auto styles = highlightInput ? draftStyles(draft, engine) : std::vector<int>{};
        const int first = qMax(0, layout.current - height + 1);
        for (int i = 0; i < height; ++i) {
            const auto &row = layout.rows[first + i];
            if (i + first == 0) put(top + i, 1, wcwidth(L'›') == 1 ? L"›" : L">", 1, A_BOLD | COLOR_PAIR(3));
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
    return refresh() != ERR;
}
}
