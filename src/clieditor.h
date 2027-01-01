#pragma once
#include "notation.h"
#include <QStringList>
#include <functional>

class Backend;

namespace CliEditor {
void setup(const Backend &engine, bool fresh, bool highlight,
           const QByteArray &confirmation, const QByteArray &providerConfirmation);
using Recall = std::function<QByteArray(int, Terminal::Mode &)>;
void setRecall(Recall recall);
void resetHistory(int limit, const QList<QByteArray> &lines);
void remember(const QByteArray &command);
bool isQuestion(const QString &line);
enum class PrivatePrompt { InlineQuestion, Question, Setup };
struct Feedback { QString text; bool valid; };
using Preview = std::function<Feedback(const QString &)>;
bool readPrivate(QString &text, PrivatePrompt prompt, Preview preview = {});
char reviewKey(bool accept);
bool confirmModel(const QString &prompt, bool *remember = nullptr);
int readKey(bool blocking);
bool readResponse(QString &text, int cursor, bool overwrite);
bool read(const QByteArray &prompt, QString &line, bool continuing = false, bool *backspace = nullptr,
          Terminal::Mode mode = Terminal::Mode::Rpn);
}
