#pragma once
#include <QStringList>

class Backend;

namespace CliEditor {
void setup(const Backend &engine, bool fresh, bool highlight);
void resetHistory(int limit, const QList<QByteArray> &lines);
void remember(const QByteArray &command);
bool isQuestion(const QString &line);
enum class PrivatePrompt { InlineQuestion, Question, Setup };
bool readPrivate(QString &text, PrivatePrompt prompt);
char reviewKey(bool accept);
bool confirmModel(const QString &prompt);
int readKey(bool blocking);
bool readResponse(QString &text, int cursor, bool overwrite);
bool read(const QByteArray &prompt, QString &line, bool continuing = false, bool *backspace = nullptr);
}
