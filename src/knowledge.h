#pragma once
#include "clihelp.h"
#include <QMap>

namespace Terminal {
struct Config;
namespace Knowledge {
inline constexpr int revision = 6;
struct Entry {
    QString id, title, question, expression, expected;
    QStringList phrases, excluded;
    bool supported;
    QString category, rpn, target;
    QString hint() const {
        return title + "\nExample: " + question + "\nRPN: " + expression +
               "\nUse the values in the user's question.\n";
    }
};

const QList<Entry> &library();
QString normalize(QString text);
enum class FunctionMode { Base, Lexical, Dynamic, Full };
struct FunctionSet {
    QStringList tokens, lines, scores;
    int estimate = 0;
    void dropLast() {
        estimate -= lines.takeLast().toUtf8().size();
        tokens.removeLast();
        scores.removeLast();
    }
};
FunctionSet discover(QString question, const QMap<QString, double> &scores,
                     FunctionMode mode, const QString &angle, int budget = 512);

QString percentageExamples();
struct Selection {
    FunctionSet functions;
    QString mode, reason, details;
    QStringList ids, hints;
    QMap<QString, double> functionScores;
    int estimate = 0;
    qint64 searchUs = 0;
    QString percentageGuide(const QString &category, bool expanded = true) const;
    void adaptExamples(const QString &physicalCategory, int budget);
    void dropLast();
};
Selection select(const QString &question, const Config &config);
QStringList topics();
CommandHelp help(const QString &topic);
}
}
