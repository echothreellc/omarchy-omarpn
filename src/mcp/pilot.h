#pragma once

#include "typed.h"

namespace Mcp::Pilot {
QJsonArray tools(QJsonArray descriptions);
QJsonObject operation(QJsonObject entry);
QJsonObject evaluate(const QJsonObject &arguments, const std::atomic_bool &cancelled, QDeadlineTimer deadline);
}
