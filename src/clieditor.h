#pragma once
#include <QStringList>

class Backend;

namespace CliEditor {
using Complete = QStringList (*)(const QString &before, const QString &prefix);
void setup(const Backend &engine, Complete complete, bool highlight);
void resetHistory(int limit, const QList<QByteArray> &lines);
void remember(const QByteArray &command);
int readKey(bool blocking);
bool readResponse(QString &text, int cursor, bool overwrite);
bool read(const QByteArray &prompt, QString &line);
}
