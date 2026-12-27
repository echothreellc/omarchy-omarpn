#pragma once

#include <QJsonObject>
#include <QJsonArray>
#include <QDeadlineTimer>
#include <atomic>

namespace Mcp {
const QJsonArray &tools();
QJsonObject failure(const char *code, const char *message, int index = -1);
QJsonObject executeTool(const QString &name, const QJsonObject &arguments,
                        const std::atomic_bool &cancelled, QDeadlineTimer deadline);
QJsonObject timeoutResult();
QJsonObject calculate(const QJsonObject &arguments, const std::atomic_bool &cancelled,
                      QDeadlineTimer deadline);
}
