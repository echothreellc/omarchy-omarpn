#pragma once
#include <QString>

namespace Decimal {
QString parse(const QString &text);
QString display(const QString &value);
QString pi();
QString calculate(const QString &key, const QString &x, const QString &y, bool degrees);
}
