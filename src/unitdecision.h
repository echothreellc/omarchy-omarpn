#pragma once
#include <QJsonObject>
#include <QMap>

namespace Terminal::Llm::UnitDecision {
using Scores = QMap<QString, double>;
QJsonObject questions(const QStringList &finalists = {}, const QString &countryHint = {});
QStringList shortlist(const Scores &scores);
Scores decode(const QJsonObject &answers, const QStringList &finalists = {});
QString winner(const Scores &scores);
bool isPhysical(const QString &category);
QString unitName(const QString &symbol);
QString hint(const QString &category);
}
