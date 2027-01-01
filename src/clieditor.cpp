#include "clieditor.h"
#include "backend.h"
#include "terminalinput.h"
#include <QRegularExpression>
#include <QScopedValueRollback>
#include <histedit.h>
#include <poll.h>
#include <termios.h>
#include <cerrno>
#include <sys/ioctl.h>
#include <unistd.h>
#include <cwchar>
#include <memory>
#include <csignal>
#include <cstdarg>
#include <algorithm>

namespace {
volatile std::sig_atomic_t cancelled = 0;
void interruptEditor(int) { cancelled = 1; }

// A delivered SIGINT must restore the terminal just like a typed Ctrl+C.
struct InterruptGuard {
    struct sigaction previous{};
    bool active;
    InterruptGuard() {
        struct sigaction handler{};
        handler.sa_handler = interruptEditor;
        sigemptyset(&handler.sa_mask);
        cancelled = 0;
        active = sigaction(SIGINT, &handler, &previous) == 0;
    }
    ~InterruptGuard() {
        if (active) sigaction(SIGINT, &previous, nullptr);
    }
};

struct Editor {
    EditLine *line = el_init("omarpn-cli", stdin, stdout, stderr);
    History *history = history_init();
    const Backend *engine = nullptr;
    Terminal::Mode mode = Terminal::Mode::Rpn;
    CliEditor::Recall recall;
    int newest = 0, selected = -1;
    bool navigating = false;
    QString original, prior;
    bool fresh = false, continuing = false;
    QByteArray confirmation, providerConfirmation;
    bool highlight = false;
    QString question;
    bool allowDrop = false, dropped = false;
    Terminal::BackspaceGuard backspace;
    QByteArray prompt;
    int columns = 0;
    QString pendingCompletion;
    ~Editor() {
        el_end(line);
        history_end(history);
    }
};

Editor &editor() {
    static Editor instance;
    return instance;
}

unsigned char backspaceKey(EditLine *el, int) {
    auto &e = editor();
    const auto *line = el_wline(el);
    if (e.backspace.suppress(line->lastchar != line->buffer)) return CC_NORM;
    if (line->cursor != line->buffer) {
        el_deletestr(el, 1);
        return CC_REFRESH;
    }
    if (line->lastchar != line->buffer || !e.allowDrop || !e.engine->hasX()) return CC_NORM;
    // Finish the read through libedit so it restores the terminal and advances the prompt.
    e.dropped = true;
    el_push(el, "\n");
    return CC_NORM;
}

unsigned char completeWord(EditLine *el, int) {
    const auto *info = el_line(el);
    const auto left = QString::fromUtf8(info->buffer, info->cursor - info->buffer);
    auto [start, length, matches, files] = Terminal::completeInteractive(*editor().engine, left, editor().continuing, editor().fresh, editor().mode);
    const bool repeated = editor().pendingCompletion == left;
    editor().pendingCompletion.clear();
    if (matches.isEmpty()) return CC_REFRESH_BEEP;
    // Keep one-Tab prefix completion even when the palette also has matches
    // inside names and descriptions. Never change the case of RPN input.
    const bool slash = left.trimmed().startsWith('/');
    if (slash && length > 0) {
        const auto prefix = left.mid(start);
        QStringList starts;
        for (const auto &choice : matches)
            if (choice.startsWith(prefix, Qt::CaseInsensitive)) starts.append(choice);
        if (!starts.isEmpty()) matches = starts;
    }
    auto common = matches.first();
    for (const auto &match : matches)
        while (!match.startsWith(common)) common.chop(1);
    if (matches.size() == 1) {
        if (!files && info->cursor == info->lastchar && Terminal::completionNeedsSpace(left.left(start) + common))
            common += ' ';
    } else editor().pendingCompletion = common.startsWith(left.mid(start)) ? left.left(start) + common : left;
    if (slash && matches.size() == 1 && length > 0) {
        el_deletestr(el, int(left.mid(start).toUcs4().size()));
        el_insertstr(el, common.toUtf8().constData());
        return CC_REFRESH;
    }
    if (common.size() > length && common.startsWith(left.mid(start))) {
        el_insertstr(el, common.mid(length).toUtf8().constData());
        return CC_REFRESH;
    }
    if (!repeated) return CC_NORM;
    const bool modes = left.left(start).simplified() == "/mode";
    if (modes)
        for (auto &match : matches) match += "  " + Terminal::modeDescription(match);
    fputs(("\n" + matches.join(modes ? "\n" : "  ") + "\n").toUtf8().constData(), stdout);
    return CC_REDISPLAY;
}

QByteArray paint(const QString &line) {
    if (editor().allowDrop && CliEditor::isQuestion(line))
        return line.left(line.indexOf('/')).toUtf8() + "\033[36m" + line.trimmed().toUtf8() + "\033[0m";
    QByteArray result;
    qsizetype offset = 0;
    for (const auto &span : Terminal::classify(*editor().engine, line, editor().mode)) {
        result += line.mid(offset, span.start - offset).toUtf8();
        switch (span.role) {
        case Terminal::Role::Command: result += "\033[36m"; break;
        case Terminal::Role::Name: result += "\033[33m"; break;
        case Terminal::Role::Number: result += "\033[32m"; break;
        case Terminal::Role::Unit: result += "\033[35m"; break;
        case Terminal::Role::Invalid: result += "\033[31m"; break;
        }
        result += line.mid(span.start, span.length).toUtf8();
        result += "\033[0m";
        offset = span.start + span.length;
    }
    result += line.mid(offset).toUtf8();
    return result;
}

// A lone Esc is Cancel. Leave CSI, SS3 and Meta sequences to libedit.
bool standaloneEscape() {
    pollfd input{STDIN_FILENO, POLLIN, 0};
    return poll(&input, 1, 50) == 0;
}

int readCharacter(EditLine *line, wchar_t *ch, el_rfunc_t reader) {
    el_wset(line, EL_GETCFN, EL_BUILTIN_GETCFN);
    const int n = el_wgetc(line, ch);
    el_wset(line, EL_GETCFN, reader);
    if (n == 1 && *ch == 27 && standaloneEscape()) *ch = 7;
    return n;
}

int responseCharacter(EditLine *line, wchar_t *ch) {
    return readCharacter(line, ch, responseCharacter);
}

int nextCharacter(EditLine *, wchar_t *);

unsigned char cancelDraft(EditLine *line, int) {
    auto &e = editor();
    if (!e.allowDrop && !e.continuing) return CC_EOF; // Decline a confirmation.
    if (e.continuing) {
        printf("\n%s\n%s", QObject::tr("Discard draft?").toUtf8().constData(), e.confirmation.constData());
        fflush(stdout);
        wchar_t ch;
        QString answer;
        while (readCharacter(line, &ch, nextCharacter) == 1) {
            if (ch == '\r' || ch == '\n') {
                if (answer == "y" || answer == "yes") {
                    if (el_wreplacestr(line, L"/cancel") != 0) return CC_ERROR;
                    putchar('\n');
                    return CC_NEWLINE;
                }
                break;
            }
            if (ch < 32 || ch > 126) break;
            answer += QChar(char(ch)).toLower();
            putchar(ch);
            fflush(stdout);
        }
        return CC_REDISPLAY;
    }
    const auto *info = el_wline(line);
    el_cursor(line, int(info->lastchar - info->cursor));
    el_deletestr(line, int(info->lastchar - info->buffer));
    e.pendingCompletion.clear();
    return CC_REFRESH;
}

// Observe libedit's event number, not just the text. Identical commands
// can have different entry modes. Only the command prompt accepts recall.
int browseHistory(History *historyList, HistEvent *event, int op, ...) {
    int result;
    if (op == H_SET) {
        va_list args;
        va_start(args, op);
        const int number = va_arg(args, int);
        va_end(args);
        result = history(historyList, event, op, number);
    } else {
        if (op != H_FIRST && op != H_LAST && op != H_NEXT && op != H_PREV && op != H_CURR && op != H_GETSIZE)
            return -1;
        result = history(historyList, event, op);
    }
    auto &e = editor();
    if (e.allowDrop && !result && (op == H_FIRST || op == H_NEXT || op == H_PREV || op == H_LAST)) {
        e.selected = e.newest - event->num;
        e.navigating = true;
    }
    return result;
}

void updateRecall(EditLine *el, int offset, bool searching) {
    auto &e = editor();
    if (!e.recall) return;
    const auto prompt = e.recall(offset, e.mode);
    if (prompt == e.prompt) return;
    e.prompt = prompt;
    const auto visible = QString::fromUtf8(prompt).remove(QRegularExpression("\001[^\001]*\001")).toStdWString();
    e.columns = wcswidth(visible.data(), visible.size());
    if (!searching) {
        putchar('\r');
        el_set(el, EL_REFRESH);
    }
}

// Paint only the display. libedit keeps ownership of the unstyled line,
// cursor, completion and incremental search buffers.
int nextCharacter(EditLine *el, wchar_t *ch) {
    const auto *info = el_wline(el);
    const auto length = info->lastchar - info->buffer;
    auto &e = editor();
    if (e.allowDrop) {
        // During incremental search libedit appends a second line containing
        // its search prompt. Only the first line is the selected command.
        const auto *end = std::find(info->buffer, info->lastchar, L'\n');
        const bool searching = end != info->lastchar;
        const auto text = QString::fromWCharArray(info->buffer, end - info->buffer);
        if (e.navigating) {
            if (e.original.isNull()) e.original = e.prior.isNull() ? QStringLiteral("") : e.prior;
            HistEvent event{};
            if (!history(e.history, &event, H_CURR) && QString::fromUtf8(event.str) == text)
                updateRecall(el, e.selected, searching);
            e.navigating = false;
        } else if (!e.original.isNull() && (text == e.original || text.isEmpty()) && text != e.prior) {
            updateRecall(el, -1, searching);
            e.original = {};
        }
        e.prior = text;
    }
    // Hand off before reading the first question character. The private
    // editor has no access to recall, macros or the command kill buffer.
    if (editor().allowDrop && length >= 5 && info->buffer[length - 1] == ' ') {
        const auto command = QString::fromWCharArray(info->buffer, length).simplified();
        if (command == "/ask" || command == "/llm retrieval test") {
            editor().question = command + " ";
            return 0;
        }
    }
    if (editor().highlight && length && editor().columns > 0) {
        winsize size{};
        ioctl(STDOUT_FILENO, TIOCGWINSZ, &size);
        const auto width = wcswidth(info->buffer, length);
        const int columns = size.ws_col ? size.ws_col : 80;
        const int rows = size.ws_row ? size.ws_row : 24;
        // Do not replay control characters or scroll a line larger than the viewport.
        if (width >= 0 && editor().columns < columns && editor().columns + width < columns * rows) {
            const int cursor = wcswidth(info->buffer, info->cursor - info->buffer);
            const int up = (editor().columns + cursor) / columns;
            const auto text = paint(QString::fromWCharArray(info->buffer, length));
            fputs("\0337\r", stdout);
            if (up) fprintf(stdout, "\033[%dA", up);
            fprintf(stdout, "\033[%dC%s\0338", editor().columns, text.constData());
            fflush(stdout);
        }
    }
    // Delegate decoding, key sequences and signals to libedit's own reader.
    return readCharacter(el, ch, nextCharacter);
}

char *prompt(EditLine *) { return editor().prompt.data(); }
}

void CliEditor::setup(const Backend &engine, bool fresh, bool highlight,
                      const QByteArray &confirmation, const QByteArray &providerConfirmation) {
    auto &e = editor();
    e.engine = &engine;
    e.fresh = fresh;
    el_set(e.line, EL_EDITOR, "emacs");
    el_set(e.line, EL_SIGNAL, 1);
    el_source(e.line, nullptr);
    el_set(e.line, EL_PROMPT_ESC, prompt, '\001');
    el_set(e.line, EL_HIST, browseHistory, e.history);
    el_set(e.line, EL_ADDFN, "complete", "Complete a word", completeWord);
    el_set(e.line, EL_BIND, "^I", "complete", nullptr);
    el_set(e.line, EL_BIND, "^R", "em-inc-search-prev", nullptr);
    el_set(e.line, EL_ADDFN, "backspace", "Erase a character or drop X", backspaceKey);
    el_set(e.line, EL_BIND, "^?", "backspace", nullptr);
    el_set(e.line, EL_BIND, "^H", "backspace", nullptr);
    el_set(e.line, EL_ADDFN, "cancel-draft", "Cancel draft", cancelDraft);
    el_set(e.line, EL_BIND, "^G", "cancel-draft", nullptr);
    e.highlight = highlight;
    e.confirmation = confirmation;
    e.providerConfirmation = providerConfirmation;
    el_wset(e.line, EL_GETCFN, nextCharacter);
}

void CliEditor::setRecall(Recall recall) { editor().recall = std::move(recall); }

void CliEditor::remember(const QByteArray &command) {
    HistEvent event{};
    if (history(editor().history, &event, H_ENTER, command.constData()) > 0) editor().newest = event.num;
}

void CliEditor::resetHistory(int limit, const QList<QByteArray> &lines) {
    HistEvent event{};
    history(editor().history, &event, H_CLEAR);
    history(editor().history, &event, H_SETSIZE, limit);
    for (const auto &line : lines) remember(line);
}

namespace {
struct PromptMode {
    InterruptGuard guard;
    termios saved{};
    bool active = false;
    const bool bracketed = qgetenv("TERM") != "dumb";

    PromptMode() {
        if (!guard.active || tcgetattr(STDIN_FILENO, &saved)) return;
        auto mode = saved;
        mode.c_lflag &= ~(ICANON | ECHO | ISIG);
        mode.c_cc[VMIN] = 1;
        mode.c_cc[VTIME] = 0;
        active = tcsetattr(STDIN_FILENO, TCSAFLUSH, &mode) == 0;
        if (active && bracketed) fputs("\033[?2004h", stdout);
    }

    bool restore() {
        if (!active) return false;
        if (bracketed) fputs("\033[?2004l", stdout);
        fflush(stdout);
        active = tcsetattr(STDIN_FILENO, TCSAFLUSH, &saved) != 0;
        return !active;
    }

    ~PromptMode() { if (active) restore(); }
};
}

// Keep consent out of libedit macros, history and completion. Discard typeahead
// and reject bracketed paste or any escape sequence at this prompt.
bool CliEditor::confirmModel(const QString &prompt, bool *remember) {
    PromptMode mode;
    if (!mode.active) return false;
    const auto &marker = remember ? editor().providerConfirmation : editor().confirmation;
    fprintf(stdout, "%s\n%s", prompt.toUtf8().constData(), marker.constData());
    fflush(stdout);
    QByteArray answer;
    bool accepted = false;
    char c;
    while (!cancelled && ::read(STDIN_FILENO, &c, 1) == 1) {
        if (c == '\n' || c == '\r') {
            if (remember) *remember = answer.toLower() == "always";
            accepted = answer.toLower() == "y" || answer.toLower() == "yes" || (remember && *remember);
            break;
        }
        if (c < 32 || c > 126 || answer.size() == (remember ? 6 : 3)) break;
        answer += c;
        putchar(c);
        fflush(stdout);
    }
    putchar('\n');
    fflush(stdout);
    return mode.restore() && accepted && !cancelled;
}

// The review has its own input boundary. Flush typeahead before printing
// choices, and consume a whole bracketed paste even across multiple reads.
char CliEditor::reviewKey(bool accept) {
    PromptMode mode;
    if (!mode.active) return 0;
    QStringList hints{"E " + QObject::tr("Edit RPN"), "Esc " + QObject::tr("Discard")};
    if (accept) hints.prepend("Enter " + QObject::tr("Accept"));
    puts(hints.join(" • ").toUtf8().constData());
    fflush(stdout);
    char choice = 0;
    bool pasting = false, burst = false;
    QByteArray marker;
    while (!choice && !cancelled) {
        char c;
        if (::read(STDIN_FILENO, &c, 1) != 1 || c == 3 || c == 4) break;
        if (pasting) {
            marker = marker.right(5) + c;
            if (marker.endsWith("\033[201~")) {
                marker.clear();
                pasting = burst = false;
            }
            continue;
        }
        if (c == 7 || (c == 27 && standaloneEscape())) {
            choice = 'd';
            break;
        }
        if (c == 27) {
            pollfd input{STDIN_FILENO, POLLIN, 0};
            // Only a complete paste opener may enter paste mode. Other
            // escape sequences cannot contribute a confirmation key.
            QByteArray sequence;
            while (sequence.size() < 5 && poll(&input, 1, 50) > 0 && ::read(STDIN_FILENO, &c, 1) == 1) {
                sequence += c;
                if (!QByteArrayLiteral("[200~").startsWith(sequence)) break;
            }
            if (sequence != "[200~") break;
            pasting = true;
        } else {
            // Reject an entire unframed burst, including a trailing Return.
            // A terminal without paste framing cannot distinguish one
            // pasted character from a single physical keystroke.
            pollfd input{STDIN_FILENO, POLLIN, 0};
            const bool more = poll(&input, 1, 0) > 0;
            const bool isolated = !burst && !more;
            burst = more;
            if (!isolated) continue;
            if (c == 'e' || c == 'E') choice = 'e';
            if (accept && (c == '\r' || c == '\n')) choice = '\n';
        }
    }
    fflush(stdout);
    return mode.restore() && !cancelled ? choice : 0;
}

int CliEditor::readKey(bool blocking) {
    termios saved{};
    if (tcgetattr(STDIN_FILENO, &saved)) return -1;
    auto mode = saved;
    mode.c_lflag &= ~(ICANON | ECHO | ISIG);
    mode.c_cc[VMIN] = 1;
    mode.c_cc[VTIME] = 0;
    if (tcsetattr(STDIN_FILENO, TCSANOW, &mode)) return -1;
    int code = 0;
    // Consume terminal escape sequences as a unit so an arrow never becomes
    // an alpha key (for example the A at the end of ESC [ A).
    bool escape = false, sequence = false;
    while (!code) {
        pollfd fd{STDIN_FILENO, POLLIN, 0};
        const int ready = poll(&fd, 1, blocking ? -1 : 0);
        if (ready < 0 && errno == EINTR) continue;
        if (!ready) break;
        unsigned char c;
        if (ready < 0 || ::read(STDIN_FILENO, &c, 1) != 1) {
            code = -1;
            break;
        }
        if (c == 27) {
            if (standaloneEscape()) {
                code = -1;
                break;
            }
            escape = true;
            sequence = false;
        } else if (escape && c >= 32) {
            if (!sequence && (c == '[' || c == 'O')) sequence = true;
            else if (!sequence || (c >= 64 && c <= 126)) escape = false;
        } else code = Terminal::keyCode(c);
    }
    tcsetattr(STDIN_FILENO, TCSANOW, &saved);
    return code;
}

bool CliEditor::isQuestion(const QString &line) {
    static const QRegularExpression pattern(R"(^\s*(?:/ask|/llm\s+retrieval\s+test)(?:\s|$))");
    return pattern.match(line).hasMatch();
}

namespace {

// Reserve one row above the private prompt. Keep all styling out of libedit.
struct LivePreview {
    CliEditor::Preview evaluate;
    QString previous;
    bool painted = false;

    void draw(EditLine *line) {
        pollfd input{STDIN_FILENO, POLLIN, 0};
        if (poll(&input, 1, 0) > 0) return; // Coalesce pasted input.
        const auto *info = el_wline(line);
        const auto length = info->lastchar - info->buffer;
        const auto draft = QString::fromWCharArray(info->buffer, length);
        if (painted && draft == previous) return;
        winsize size{};
        if (ioctl(STDOUT_FILENO, TIOCGWINSZ, &size) || size.ws_col < 4 || size.ws_row < 2) return;
        const int width = wcswidth(info->buffer, length);
        const int cursor = wcswidth(info->buffer, info->cursor - info->buffer);
        // The "? " prompt takes two cells. Never move above the viewport.
        if (width < 0 || cursor < 0 || (width + 2) / size.ws_col >= size.ws_row - 1) return;
        const auto feedback = evaluate(draft);
        const auto message = feedback.text.toStdWString();
        int remaining = size.ws_col - 1;
        size_t count = 0;
        for (const auto c : message) {
            const int cells = wcwidth(c);
            if (cells < 0 || (remaining -= cells) < 0) break;
            ++count;
        }
        fprintf(stdout, "\0337\r\033[%dA\033[2K%s%s\033[0m\0338",
                1 + (cursor + 2) / size.ws_col, feedback.valid ? "\033[32m" : "\033[31m",
                QString::fromWCharArray(message.data(), count).toUtf8().constData());
        fflush(stdout);
        previous = draft;
        painted = true;
    }
};

LivePreview *activePreview = nullptr;

int privateCharacter(EditLine *line, wchar_t *ch) {
    if (activePreview) activePreview->draw(line);
    std::mbstate_t state{};
    while (!cancelled) {
        char c;
        if (::read(STDIN_FILENO, &c, 1) != 1 || c == 3 || c == 4 || c == 7) return 0;
        if (c == 27 && standaloneEscape()) return 0;
        const auto n = std::mbrtowc(ch, &c, 1, &state);
        if (n == size_t(-1) || !n) return 0;
        if (n != size_t(-2)) return 1;
    }
    return 0;
}

struct Initial { std::wstring text; int cursor; };
using Line = std::unique_ptr<EditLine, decltype(&el_end)>;
Line responseEditor(bool privateInput) {
    Line owner(el_init("omarpn-input", stdin, stdout, stderr), el_end);
    auto *line = owner.get();
    if (!line) return owner;
    el_set(line, EL_EDITOR, "emacs");
    el_set(line, EL_SIGNAL, privateInput ? 0 : 1);
    if (!privateInput) el_wset(line, EL_GETCFN, responseCharacter);
    if (privateInput) {
        el_set(line, EL_SETTY, "-d", "-isig", nullptr);
        el_wset(line, EL_GETCFN, privateCharacter);
        // Do not expose a previous private line through yank or search.
        for (const char *key : {"^Y", "^R", "^S", "^P", "^N"})
            el_set(line, EL_BIND, key, "ed-unassigned", nullptr);
    }
    el_set(line, EL_PROMPT, +[](EditLine *) -> const char * { return "> "; });
    el_set(line, EL_ADDFN, "cancel-input", "Cancel input",
           +[](EditLine *, int) -> unsigned char { return CC_EOF; });
    el_set(line, EL_BIND, "^G", "cancel-input", nullptr);
    // Insert data as text, never as editor keystrokes. libedit resets the
    // line at the start of el_wgets, so initialize it from a bound action.
    el_set(line, EL_ADDFN, "initial-text", "Initial text",
           +[](EditLine *editor, int) -> unsigned char {
               void *data = nullptr;
               el_get(editor, EL_CLIENTDATA, &data);
               el_set(editor, EL_CLIENTDATA, nullptr);
               const auto *initial = static_cast<Initial *>(data);
               if (!initial || (!initial->text.empty() && el_winsertstr(editor, initial->text.c_str()) < 0)) return CC_ERROR;
               if (initial->cursor >= 0)
                   el_cursor(editor, initial->cursor - int(initial->text.size()));
               return CC_REFRESH;
           });
    el_set(line, EL_BIND, "^X", "initial-text", nullptr);
    el_set(line, EL_BIND, "^]", "em-toggle-overwrite", nullptr);
    return owner;
}

bool responseLine(EditLine *line, QString &text, int cursor, bool overwrite) {
    if (!line) return false;
    Initial initial{text.toStdWString(), cursor};
    if (cursor < 0 && !overwrite) {
        if (!text.isEmpty()) el_wpush(line, initial.text.c_str());
    } else {
        el_set(line, EL_CLIENTDATA, &initial);
        el_wpush(line, overwrite ? L"\030\035" : L"\030");
    }
    int count = 0;
    const auto *reply = el_wgets(line, &count);
    el_set(line, EL_CLIENTDATA, nullptr);
    const bool submitted = reply && count > 0 && reply[count - 1] == '\n';
    if (submitted) text = QString::fromWCharArray(reply, count - 1);
    return submitted;
}

}

bool CliEditor::readResponse(QString &text, int cursor, bool overwrite) {
    static auto response = responseEditor(false);
    return responseLine(response.get(), text, cursor, overwrite);
}

bool CliEditor::readPrivate(QString &text, PrivatePrompt prompt, Preview preview) {
    InterruptGuard guard;
    if (!guard.active) return false;
    // Reuse one isolated editor. Repeated el_init calls allocate terminal
    // capability data in ncurses which outlives the individual editor.
    static auto input = responseEditor(true);
    // Activate edit mode before the prompt becomes visible. Otherwise a
    // fast Ctrl+C can be swallowed by the terminal's line discipline.
    if (!input || el_set(input.get(), EL_PREP_TERM, 1) < 0) return false;
    if (prompt == PrivatePrompt::InlineQuestion) {
        fputc('\r', stdout);
        el_set(input.get(), EL_PROMPT_ESC, ::prompt, '\001');
    } else el_set(input.get(), EL_PROMPT, prompt == PrivatePrompt::Question
        ? +[](EditLine *) -> const char * { return "? "; }
        : +[](EditLine *) -> const char * { return "> "; });
    LivePreview live{std::move(preview), {}};
    QScopedValueRollback<LivePreview *> restore(activePreview, live.evaluate ? &live : nullptr);
    if (activePreview) puts("");
    const bool submitted = responseLine(input.get(), text, text.toUcs4().size(), false);
    el_set(input.get(), EL_PREP_TERM, 0);
    el_reset(input.get());
    if (!submitted || cancelled) {
        tcflush(STDIN_FILENO, TCIFLUSH);
        puts("");
        return false;
    }
    return true;
}

bool CliEditor::read(const QByteArray &prompt, QString &line, bool continuing, bool *backspace, Terminal::Mode mode) {
    editor().mode = mode;
    auto &e = editor();
    e.backspace.reset();
    e.allowDrop = backspace && !continuing;
    e.navigating = false;
    e.original = {};
    e.prior = {};
    e.dropped = false;
    e.continuing = continuing;
    e.pendingCompletion.clear();
    auto visible = QString::fromUtf8(prompt).remove(QRegularExpression("\001[^\001]*\001")).toStdWString();
    e.columns = wcswidth(visible.data(), visible.size());
    do {
        e.question.clear();
        e.prompt = prompt;
        int count = 0;
        // Enable editing before announcing the prompt, including Ctrl+R.
        el_set(e.line, EL_PREP_TERM, 1);
        const char *input = el_gets(e.line, &count);
        el_set(e.line, EL_PREP_TERM, 0);
        if (backspace) *backspace = e.dropped;
        if (e.question.isEmpty()) {
            if (!input) return false;
            line = QString::fromUtf8(input, count);
            if (line.endsWith('\n')) line.chop(1);
            return true;
        }
        // Keep the command color in the display prompt only. The trailing
        // space carries the reset before the private editor draws any input.
        e.prompt += e.highlight
            ? "\001\033[36m\001" + e.question.chopped(1).toUtf8() + "\001\033[0m\001 "
            : e.question.toUtf8();
        QString text;
        if (readPrivate(text, PrivatePrompt::InlineQuestion)) {
            line = e.question + text;
            return true;
        }
    } while (true);
}
