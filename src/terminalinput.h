#pragma once

#include <QStringList>

class Backend;

namespace Terminal {
// Offsets and lengths index the original QString (UTF-16 code units).
enum class Role { Command, Name, Number, Unit, Invalid };
struct Span {
    qsizetype start, length;
    Role role;
};
struct Completion {
    qsizetype start, length;
    QStringList candidates;
};

QList<Span> classify(const Backend &engine, const QString &line);
Completion complete(const Backend &engine, const QString &left, bool continuing, bool fresh);
const QStringList &slashCommands(bool continuing);
bool isSlashCommand(const QString &line);
bool incomplete(const QString &line);
int keyCode(unsigned char c);
}
