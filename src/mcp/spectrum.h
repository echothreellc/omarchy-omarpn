#pragma once

#include "decimal.h"
#include <QJsonArray>

namespace Mcp {
// A failed Schur factorization may return no factor or a single error
// sentinel. Never turn either into an empty or partial successful spectrum.
inline QJsonArray spectrum(const QList<QList<Decimal::Fraction>> &factors, bool repeated) {
    if (factors.size() != 1 || factors.first().size() != 2) return {};
    QJsonArray values;
    for (const auto &root : factors.first()) {
        if (root.error != Decimal::Error::None || root.decimal.isEmpty()) return {};
        values.append(root.decimal);
    }
    if ((values[0] == values[1]) != repeated) return {};
    return values;
}
}
