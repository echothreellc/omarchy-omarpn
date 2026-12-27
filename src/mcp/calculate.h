#pragma once

#include <QJsonObject>
#include <QDeadlineTimer>
#include <atomic>

namespace Mcp {
QJsonObject toolDescription();
QJsonObject timeoutResult();
QJsonObject calculate(const QJsonObject &arguments, const std::atomic_bool &cancelled,
                      QDeadlineTimer deadline);
}
