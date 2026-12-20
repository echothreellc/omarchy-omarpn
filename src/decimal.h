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

Result parse(const QString &text, int base = 10);
// Returns an empty string for values that require decimal notation.
QString integerText(const QString &value, int base);
QString display(const QString &value, int mode, int precision, bool group, bool swap);
QString pi();
Result calculate(const QString &key, const QString &x, const QString &y, bool degrees);
}
