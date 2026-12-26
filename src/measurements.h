#pragma once
#include <QStringList>
#include <QHash>

namespace Terminal::Llm {
struct Measurement {
    QString source, number, unit;
    qsizetype offset, group;
    QString token() const { return number + "_" + unit; }
};

struct Measurements {
    QList<Measurement> inputs;
    QString target, ambiguity;
    QStringList choices;
    bool invalid = false;
    qsizetype targetStart = -1, targetEnd = -1;
    QStringList directConversion(const QString &text) const;
    QStringList groups() const;
    QStringList references() const;
    QString substitute(QString text) const;
    bool alreadyKnown(const QString &question) const;
    bool extraFactor(const QStringList &tokens, const QString &text) const;
    bool expand(QStringList &tokens) const;
    bool binds(const QStringList &tokens) const;
};
Measurements recognize(const QString &text, const QHash<QString, QString> &answers = {});
}
