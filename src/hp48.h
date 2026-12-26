#pragma once

class QString;
class QTextStream;

// Translate one User RPL program without running it or opening a session.
int translateHp48(const QString &path, bool importing, QTextStream &output, QTextStream &errors);
