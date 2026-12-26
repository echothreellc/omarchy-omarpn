#pragma once
#include <QJsonObject>
#include <QMap>

namespace Terminal::Llm::UnitDecision {
using Scores = QMap<QString, double>;
QJsonObject questions(const QStringList &finalists = {});
QStringList shortlist(const Scores &scores);
Scores decode(const QJsonObject &answers, const QStringList &finalists = {});
QString winner(const Scores &scores);
QString hint(const QString &category);
}
