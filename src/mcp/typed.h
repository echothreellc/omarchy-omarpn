#pragma once

#include "calculate.h"

namespace Mcp {
struct TypedTool {
    QJsonObject schema;
    QJsonArray operations;
    QJsonObject (*evaluate)(const QJsonArray &, const std::atomic_bool &, QDeadlineTimer);
};

const QList<TypedTool> &typedTools();
}
