#include "decimal.h"
#include <QRegularExpression>
#include <mpfr.h>

namespace {
// Keep guard bits while evaluating, then round once to a decimal stack value.
constexpr int digits = 64;
constexpr auto nearest = MPFR_RNDN;
struct Number {
    mpfr_t v;
    Number() { mpfr_init2(v, 512); }
    explicit Number(const QString &text) : Number() {
        // Preserve every integer bit for angle reduction and odd/even powers.
        const int marker = text.indexOf('e', 0, Qt::CaseInsensitive);
        const int exponent = marker < 0 ? 0 : text.mid(marker + 1).toInt();
        if (exponent > 64 && exponent <= 10064)
            mpfr_set_prec(v, 512 + 4 * exponent);
        mpfr_set_str(v, text.toLatin1().constData(), 10, nearest);
    }
    Number(const Number &) = delete;
    Number &operator=(const Number &) = delete;
    ~Number() { mpfr_clear(v); }

    QString format(int precision = digits) const {
        if (!mpfr_number_p(v)) return {};
        if (mpfr_zero_p(v)) return "0";
        mpfr_exp_t exponent;
        char buffer[digits + 3];
        mpfr_get_str(buffer, &exponent, 10, precision, v, nearest);
        if (exponent < -9999 || exponent > 10001) return {};
        QString mantissa = QString::fromLatin1(buffer);
        const bool negative = mantissa.startsWith('-');
        if (negative) mantissa.remove(0, 1);
        while (mantissa.endsWith('0')) mantissa.chop(1);
        if (exponent > precision || exponent <= -4) {
            if (mantissa.size() > 1) mantissa.insert(1, '.');
            mantissa += "e" + QString::number(exponent - 1);
        } else if (exponent <= 0) {
            mantissa.prepend("0." + QString(-exponent, '0'));
        } else if (exponent < mantissa.size()) {
            mantissa.insert(exponent, '.');
        } else {
            mantissa = mantissa.leftJustified(exponent, '0');
        }
        return negative ? "-" + mantissa : mantissa;
    }
};
}

QString Decimal::parse(const QString &text) {
    static const QRegularExpression syntax(
        "\\A[+-]?(?:[0-9]+(?:\\.[0-9]*)?|\\.[0-9]+)(?:[eE][+-]?[0-9]{1,5})?\\z");
    if (text.size() > 100 || !syntax.match(text).hasMatch()) return {};
    return Number(text).format();
}

QString Decimal::display(const QString &value) {
    return Number(value).format(20);
}

QString Decimal::pi() {
    Number p;
    mpfr_const_pi(p.v, nearest);
    return p.format();
}

QString Decimal::calculate(const QString &key, const QString &value, const QString &base, bool degrees) {
    Number x(value), result;
    auto r = result.v;
    mpfr_clear_flags();
    if (key == "sign") mpfr_neg(r, x.v, nearest);
    else if (key == "sqrt") mpfr_sqrt(r, x.v, nearest);
    else if (key == "square") mpfr_sqr(r, x.v, nearest);
    else if (key == "inv") mpfr_ui_div(r, 1, x.v, nearest);
    else if (key == "ln") mpfr_log(r, x.v, nearest);
    else if (key == "log") mpfr_log10(r, x.v, nearest);
    else if (key == "exp") mpfr_exp(r, x.v, nearest);
    else if (key == "ten") mpfr_exp10(r, x.v, nearest);
    else if (key == "sinh") mpfr_sinh(r, x.v, nearest);
    else if (key == "cosh") mpfr_cosh(r, x.v, nearest);
    else if (key == "tanh") mpfr_tanh(r, x.v, nearest);
    else if (key == "asinh") mpfr_asinh(r, x.v, nearest);
    else if (key == "acosh") mpfr_acosh(r, x.v, nearest);
    else if (key == "atanh") mpfr_atanh(r, x.v, nearest);
    else if (key == "fact") {
        if (!mpfr_integer_p(x.v) || mpfr_sgn(x.v) < 0 || mpfr_cmp_ui(x.v, 4000) > 0) return {};
        mpfr_fac_ui(r, mpfr_get_ui(x.v, nearest), nearest);
    } else if (key == "sin" || key == "cos" || key == "tan") {
        // Only snap exact decimal matches to a quarter turn. A tolerance
        // would make valid tangents near the poles indistinguishable from errors.
        if (!degrees && mpfr_cmpabs_ui(x.v, 1000000000) < 0) {
            Number quarter, turns, candidate;
            mpfr_const_pi(quarter.v, nearest);
            mpfr_div_ui(quarter.v, quarter.v, 2, nearest);
            mpfr_div(turns.v, x.v, quarter.v, nearest);
            const long n = mpfr_get_si(turns.v, nearest);
            const auto fullPi = pi();
            for (const auto &unit : {quarter.format(), fullPi}) {
                Number multiple(unit);
                mpfr_mul_si(candidate.v, multiple.v, n, nearest);
                if (unit == fullPi) mpfr_div_ui(candidate.v, candidate.v, 2, nearest);
                if (candidate.format() == value) {
                    mpfr_set_si(x.v, (n % 4) * 90, nearest);
                    degrees = true;
                    break;
                }
            }
        }
        if (degrees) {
            if (key == "sin") mpfr_sinu(r, x.v, 360, nearest);
            else if (key == "cos") mpfr_cosu(r, x.v, 360, nearest);
            else mpfr_tanu(r, x.v, 360, nearest);
        } else {
            if (key == "sin") mpfr_sin(r, x.v, nearest);
            else if (key == "cos") mpfr_cos(r, x.v, nearest);
            else mpfr_tan(r, x.v, nearest);
        }
    } else if (key == "asin") {
        if (degrees) mpfr_asinu(r, x.v, 360, nearest);
        else mpfr_asin(r, x.v, nearest);
    } else if (key == "acos") {
        if (degrees) mpfr_acosu(r, x.v, 360, nearest);
        else mpfr_acos(r, x.v, nearest);
    } else if (key == "atan") {
        if (degrees) mpfr_atanu(r, x.v, 360, nearest);
        else mpfr_atan(r, x.v, nearest);
    } else {
        Number y(base);
        if (key == "+") mpfr_add(r, y.v, x.v, nearest);
        else if (key == "-") mpfr_sub(r, y.v, x.v, nearest);
        else if (key == "*") mpfr_mul(r, y.v, x.v, nearest);
        else if (key == "/") mpfr_div(r, y.v, x.v, nearest);
        else if (key == "^") mpfr_pow(r, y.v, x.v, nearest);
        else if (key == "root") {
            if (mpfr_zero_p(x.v)) return {};
            if (mpfr_integer_p(x.v) && mpfr_fits_slong_p(x.v, nearest)) {
                mpfr_rootn_si(r, y.v, mpfr_get_si(x.v, nearest), nearest);
            } else {
                Number reciprocal;
                mpfr_ui_div(reciprocal.v, 1, x.v, nearest);
                mpfr_pow(r, y.v, reciprocal.v, nearest);
            }
        } else if (key == "%") {
            mpfr_mul(r, y.v, x.v, nearest);
            mpfr_div_ui(r, r, 100, nearest);
        }
    }
    if (mpfr_underflow_p()) return {};
    return result.format();
}
