#include "clieditor.h"
#include "backend.h"
#include <QRegularExpression>
#include <histedit.h>
#include <poll.h>
#include <termios.h>
#include <cerrno>
#include <sys/ioctl.h>
#include <unistd.h>
#include <cwchar>
#include <memory>

namespace {
struct Editor {
    EditLine *line = el_init("omarpn-cli", stdin, stdout, stderr);
    History *history = history_init();
    const Backend *engine = nullptr;
    CliEditor::Complete complete = nullptr;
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

unsigned char completeWord(EditLine *el, int) {
    const auto *info = el_line(el);
    const auto left = QString::fromUtf8(info->buffer, info->cursor - info->buffer);
    const auto start = left.lastIndexOf(' ') + 1;
    const auto prefix = left.mid(start);
    auto matches = editor().complete(left.left(start).simplified(), prefix);
    const bool repeated = editor().pendingCompletion == left;
    editor().pendingCompletion.clear();
    if (matches.isEmpty()) return CC_REFRESH_BEEP;
    auto common = matches.first();
    for (const auto &match : matches)
        while (!match.startsWith(common)) common.chop(1);
    if (matches.size() == 1) common += ' ';
    else editor().pendingCompletion = left.left(start) + common;
    if (common.size() > prefix.size()) {
        el_insertstr(el, common.mid(prefix.size()).toUtf8().constData());
        return CC_REFRESH;
    }
    if (!repeated) return CC_NORM;
    fputs(("\n" + matches.join("  ") + "\n").toUtf8().constData(), stdout);
    return CC_REDISPLAY;
}

QByteArray paint(const QString &line) {
    static const QStringList commands = Backend::operations + Backend::controlWords +
        Backend::reports + Backend::variableActions + Backend::statisticsKeys +
        QStringList{"{", "}", "<<", ">>", "«", "»", "->", "→", "help", "history", "results", "quit",
                    ":full", ":run", ":session", ":back", ":show", ":cancel"};
    static const QRegularExpression name("^[a-zA-Z][a-zA-Z0-9_]*$");
    auto colored = [](const QString &text, const char *style) {
        return QByteArray("\033[") + style + "m" + text.toUtf8() + "\033[0m";
    };
    QByteArray result;
    // Use the same object boundaries as execution. Preserve every gap so
    // repainting never changes the cursor position or spacing inside arrays.
    int wordBase = 0;
    QList<int> enclosingBases;
    qsizetype offset = 0;
    const auto words = Backend::tokenize(line, false);
    for (const auto &token : words) {
        const auto start = line.indexOf(token, offset);
        result += line.mid(offset, start - offset).toUtf8();
        offset = start + token.size();
        if (commands.contains(token)) {
            // Preview base changes locally inside a program definition.
            if (token == "<<" || token == "«") enclosingBases.append(wordBase);
            else if ((token == ">>" || token == "»") && !enclosingBases.isEmpty())
                wordBase = enclosingBases.takeLast();
            else if (const int base = Backend::commandBase(token)) wordBase = base;
            result += colored(token, "36");
        } else if (token.startsWith('"') || token.startsWith("'")) {
            // An unfinished quote can contain spaces and command names.
            if (token.size() == 1 || !token.endsWith(token.front())) {
                result += colored(line.mid(start), "33");
                return result;
            }
            result += colored(token, "33");
        } else if (token == "α" || name.match(token).hasMatch()) result += colored(token, "33");
        else if (token.startsWith('!')) result += colored(token, "32");
        else {
            const bool valid = editor().engine->validLiteral(token, wordBase);
            const auto split = token.indexOf('_');
            if (split > 0 && !token.startsWith('[') && !token.startsWith('#') &&
                (valid || editor().engine->validLiteral(token.left(split)))) {
                result += colored(token.left(split), "32");
                result += colored(token.mid(split), valid ? "35" : "31");
            } else result += colored(token, valid ? "32" : "31");
        }
    }
    result += line.mid(offset).toUtf8();
    return result;
}

// Paint only the display. libedit keeps ownership of the unstyled line,
// cursor, completion and incremental search buffers.
int nextCharacter(EditLine *el, wchar_t *ch) {
    const auto *info = el_wline(el);
    const auto length = info->lastchar - info->buffer;
    if (length && editor().columns > 0) {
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
    el_wset(el, EL_GETCFN, EL_BUILTIN_GETCFN);
    const int n = el_wgetc(el, ch);
    el_wset(el, EL_GETCFN, nextCharacter);
    return n;
}

char *prompt(EditLine *) { return editor().prompt.data(); }
}

void CliEditor::setup(const Backend &engine, Complete complete, bool highlight) {
    auto &e = editor();
    e.engine = &engine;
    e.complete = complete;
    el_set(e.line, EL_EDITOR, "emacs");
    el_set(e.line, EL_SIGNAL, 1);
    el_source(e.line, nullptr);
    el_set(e.line, EL_PROMPT_ESC, prompt, '\001');
    el_set(e.line, EL_HIST, history, e.history);
    el_set(e.line, EL_ADDFN, "complete", "Complete a word", completeWord);
    el_set(e.line, EL_BIND, "^I", "complete", nullptr);
    el_set(e.line, EL_BIND, "^R", "em-inc-search-prev", nullptr);
    if (highlight) el_wset(e.line, EL_GETCFN, nextCharacter);
}

void CliEditor::remember(const QByteArray &command) {
    HistEvent event{};
    history(editor().history, &event, H_ENTER, command.constData());
}

void CliEditor::resetHistory(int limit, const QList<QByteArray> &lines) {
    HistEvent event{};
    history(editor().history, &event, H_CLEAR);
    history(editor().history, &event, H_SETSIZE, limit);
    for (const auto &line : lines) remember(line);
}

// HP 48G/GX Pocket Guide, alpha keyboard and pp. 38–39. A plane
// is needed for WAIT. KEY strips it to identify the physical key.
static int keyCode(unsigned char c) {
    if (c >= '0' && c <= '9') {
        static constexpr int digits[]{92, 82, 83, 84, 72, 73, 74, 62, 63, 64};
        return digits[c - '0'] * 10 + 1;
    }
    const bool lower = c >= 'a' && c <= 'z';
    if (lower || (c >= 'A' && c <= 'Z')) {
        const int i = c - (lower ? 'a' : 'A');
        const int position = i < 24 ? (1 + i / 6) * 10 + 1 + i % 6 : 52 + i - 24;
        return position * 10 + (lower ? 5 : 4);
    }
    switch (c) {
    case '\r': case '\n': return 511;
    case '\b': case 127: return 551;
    case '/': return 651;
    case '*': return 751;
    case '-': return 851;
    case '.': return 931;
    case ' ': return 941;
    case '+': return 951;
    case 3: case 4: case 7: return -1;
    default: return 0;
    }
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
            escape = true;
            sequence = false;
        } else if (escape && c >= 32) {
            if (!sequence && (c == '[' || c == 'O')) sequence = true;
            else if (!sequence || (c >= 64 && c <= 126)) escape = false;
        } else code = keyCode(c);
    }
    tcsetattr(STDIN_FILENO, TCSANOW, &saved);
    return code;
}

bool CliEditor::readResponse(QString &text, int cursor, bool overwrite) {
    struct Initial { std::wstring text; int cursor; };
    // Separate editor so responses never use command history or completion.
    static std::unique_ptr<EditLine, decltype(&el_end)> response([] {
        EditLine *line = el_init("omarpn-input", stdin, stdout, stderr);
        if (!line) return line;
        el_set(line, EL_EDITOR, "emacs");
        el_set(line, EL_SIGNAL, 1);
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
        return line;
    }(), el_end);
    auto *line = response.get();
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

bool CliEditor::read(const QByteArray &prompt, QString &line) {
    auto &e = editor();
    e.pendingCompletion.clear();
    e.prompt = prompt;
    auto visible = QString::fromUtf8(prompt).remove(QRegularExpression("\001[^\001]*\001")).toStdWString();
    e.columns = wcswidth(visible.data(), visible.size());
    int count = 0;
    const char *input = el_gets(e.line, &count);
    if (!input) return false;
    line = QString::fromUtf8(input, count).trimmed();
    return true;
}
