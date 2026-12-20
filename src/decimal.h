#pragma once
#include <QString>

namespace Decimal {
QString parse(const QString &text);
QString display(const QString &value, int mode, int precision, bool group, bool swap);
QString pi();
QString calculate(const QString &key, const QString &x, const QString &y, bool degrees);
}
