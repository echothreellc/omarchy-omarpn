#include "clieditor.h"
#include "backend.h"
#include "decimal.h"
#include <QRegularExpression>
#include <histedit.h>
#include <sys/ioctl.h>
#include <unistd.h>
#include <cwchar>
#include <memory>

namespace {
struct Editor {
    EditLine *line = el_init("omarpn-cli", stdin, stdout, stderr);
    History *history = history_init();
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
        QStringList{"<<", ">>", "«", "»", "->", "→", "help", "history", "results", "quit",
                    ":full", ":run", ":session", ":back", ":show", ":cancel"};
    static const QRegularExpression name("^[a-zA-Z][a-zA-Z0-9_]*$");
    static const QRegularExpression word("^#[+-]?(?:[01]+b|[0-7]+o|[0-9]+d|[0-9A-Fa-f]+h?)$");
    static const QRegularExpression tokens(R"(\x22(?:[^\x22\\]|\\.)*+\x22?|'[^']*'?|\S+|\s+)");
    auto colored = [](const QString &text, const char *style) {
        return QByteArray("\033[") + style + "m" + text.toUtf8() + "\033[0m";
    };
    QByteArray result;
    auto parts = tokens.globalMatch(line);
    while (parts.hasNext()) {
        const auto token = parts.next().captured();
        if (token.front().isSpace()) result += token.toUtf8();
        else if (commands.contains(token)) result += colored(token, "36");
        else if (token.startsWith('"') || token.startsWith("'") || name.match(token).hasMatch()) result += colored(token, "33");
        else if (word.match(token).hasMatch() || token.startsWith('!')) result += colored(token, "32");
        else {
            const auto split = token.indexOf('_');
            const auto value = token.left(split);
            const bool fraction = value.contains('/') || value.contains("π");
            const auto error = fraction ? Decimal::parseFraction(value).error : Decimal::parse(value).error;
            if (error != Decimal::Error::None) result += colored(token, "31");
            else {
                result += colored(value, "32");
                if (split >= 0) {
                    const auto unit = token.mid(split + 1);
                    static const QStringList aliases{"°", "°C", "°F", "′", "″"};
                    const bool valid = !unit.isEmpty() && (aliases.contains(unit) || Decimal::validUnit(unit));
                    result += colored(token.mid(split), valid ? "35" : "31");
                }
            }
        }
    }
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

void CliEditor::setup(Complete complete, bool highlight) {
    auto &e = editor();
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

bool CliEditor::readResponse(QString &text) {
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
        return line;
    }(), el_end);
    auto *line = response.get();
    if (!line) return false;
    if (!text.isEmpty()) el_wpush(line, text.toStdWString().c_str());
    int count = 0;
    const auto *reply = el_wgets(line, &count);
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
