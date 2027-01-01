#pragma once
#include <QString>
#include <QStringList>

namespace Decimal {
inline constexpr int maxBits = 64;
enum class Error {
    None, InvalidUnit, IncompatibleUnits, InvalidNumber, DivisionByZero, LogArgument, LogBase, NegativeSquareRoot,
    ZeroDegree, InvalidRoot, Factorial, Tangent, InverseTrig, Acosh, Atanh,
    Undefined, SingularFit, Overflow, Underflow, IntegerRequired, InvalidBit, InvalidCount
};

struct Result {
    QString value;
    Error error = Error::None;
};

struct ComplexResult {
    QString real, imaginary;
    Error error = Error::None;
};
Result magnitude(const QString &real, const QString &imaginary);
Result argument(const QString &real, const QString &imaginary, unsigned long turn);
// Alternating real and imaginary coordinates. Subtract the second term for CROSS.
ComplexResult complexDot(const QStringList &y, const QStringList &x, bool difference = false);
QList<QList<ComplexResult>> complexFactor(const QString &key, const QStringList &cells, int columns);
QList<ComplexResult> complexSystem(const QString &key, const QStringList &cells, int n, const QStringList &rhs);
ComplexResult direction(const QString &real, const QString &imaginary);
ComplexResult parseComplex(const QString &text);
ComplexResult complexArithmetic(const QString &key, const QString &yr, const QString &yi,
                                const QString &xr, const QString &xi);

struct Quantity {
    Result number;
    QString unit;
};
const QStringList &unitSymbols();
bool validUnit(const QString &unit);
Quantity quantity(const QString &key, const QString &x, const QString &xu,
                  const QString &y, const QString &yu);

struct Fraction {
    QString decimal;
    QString label;
    Error error = Error::None;
};
QList<QList<Fraction>> factor(const QString &key, const QStringList &cells, int columns);
QList<Fraction> linearSystem(const QString &key, const QStringList &cells, int columns, const QStringList &rhs);
Fraction dotProduct(const QStringList &y, const QStringList &x);
Result vectorNorm(const QStringList &values);
Fraction determinant2(const QString &a, const QString &b, const QString &c, const QString &d);
Fraction parseFraction(const QString &text);
Fraction approximate(const QString &decimal, bool timesPi);
Fraction fractionOperation(const QString &key, const QString &x, const QString &y);

bool compare(const QString &key, const QString &y, const QString &x);
Result upperTail(const QString &key, const QStringList &args);
QString bestFit(const QStringList &x, const QStringList &y, const QStringList &models);
QList<Result> pairedStatistics(const QString &key, const QStringList &x, const QStringList &y,
                               const QString &model, const QString &input);
Result statistic(const QString &key, const QStringList &values);
Result parse(const QString &text, int base = 10, bool integer = false);
// Returns an empty string for values that require decimal notation.
QString integerText(const QString &value, int base, int bits);
QString toWord(const QString &value, int bits);
int roundedSize(const QString &value, int maximum);
int bitArity(const QString &key);
Result calculateBits(const QString &key, const QString &x, const QString &y, int bits);
// For both calculation paths, turn is units per revolution or zero for radians.
Result calculateWord(const QString &key, const QString &x, const QString &y, int bits, unsigned long turn);
QString display(const QString &value, int mode, int precision, bool group, bool swap);
QString pi();
QString tau();
QString phi();
Result calculate(const QString &key, const QString &x, const QString &y, unsigned long turn);
}
