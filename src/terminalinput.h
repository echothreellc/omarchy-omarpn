#pragma once
#include "notation.h"

#include <QElapsedTimer>
#include <QStringList>

class Backend;

namespace Terminal {
// Terminals normally send no key-up event. Keep a run that started in
// the editor out of the stack, including the delay before the first repeat.
class BackspaceGuard {
public:
    bool suppress(bool editing) {
        if (!editing && (!lastEdit.isValid() || lastEdit.elapsed() >= 750)) return false;
        lastEdit.start();
        return !editing;
    }
    void reset() { lastEdit.invalidate(); }

private:
    QElapsedTimer lastEdit;
};

// Offsets and lengths index the original QString (UTF-16 code units).
enum class Role { Command, Name, Number, Unit, Invalid };
struct Span {
    qsizetype start, length;
    Role role;
};
struct Completion {
    qsizetype start, length;
    QStringList candidates;
    bool files = false;
};

QList<Span> classify(const Backend &engine, const QString &line, Mode mode = Mode::Rpn);
Completion complete(const Backend &engine, const QString &left, bool continuing);
// Interactive editors only. May enumerate local paths and session names.
Completion completeInteractive(const Backend &engine, const QString &left, bool continuing, bool fresh, Mode mode = Mode::Rpn);
const QStringList &slashCommands(bool continuing);
// Start of the final verbatim path operand, or -1 before that operand.
qsizetype fileArgument(const QString &line);
QStringList commandMatches(const Backend &engine, const QString &prefix, bool continuing);
QString modeDescription(const QString &name);
bool completionNeedsSpace(const QString &completed);
bool isSlashCommand(const QString &line);
bool incomplete(const QString &line);
int keyCode(unsigned char c);
}
