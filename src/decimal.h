#pragma once
#include <QString>

namespace Decimal {
enum class Error {
    None, InvalidNumber, DivisionByZero, LogArgument, LogBase, NegativeSquareRoot,
    ZeroDegree, InvalidRoot, Factorial, Tangent, InverseTrig, Acosh, Atanh,
    Undefined, Overflow, Underflow
};

struct Result {
    QString value;
    Error error = Error::None;
};

Result parse(const QString &text);
QString display(const QString &value, int mode, int precision, bool group, bool swap);
QString pi();
Result calculate(const QString &key, const QString &x, const QString &y, bool degrees);
}
