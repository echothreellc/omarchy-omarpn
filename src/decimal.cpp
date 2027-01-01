#include "decimal.h"
#include <QRegularExpression>
#include <QMap>
#include <algorithm>
#include <array>
#include <numeric>
#include <vector>
#include <mpfr.h>
#include <mpc.h>
#include <gmpxx.h>

namespace {
using Decimal::Error;
using Decimal::Result;
// Keep guard bits while evaluating, then round once to a decimal stack value.
constexpr int digits = 64;
constexpr auto nearest = MPFR_RNDN;
// Exponent is the position of the decimal point relative to the first digit.
QString standardText(QString mantissa, int exponent, int precision) {
    if (mantissa.startsWith('0')) return "0";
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
    return mantissa;
}

struct Number {
    mpfr_t v;
    Number() { mpfr_init2(v, 512); }
    explicit Number(const QString &text) : Number() {
        // Preserve every integer bit for angle reduction and odd/even powers.
        const int marker = text.indexOf('e', 0, Qt::CaseInsensitive);
        const int exponent = marker < 0 ? 0 : text.mid(marker + 1).toInt();
        if (exponent > 64 && exponent <= 20128)
            mpfr_set_prec(v, 512 + 4 * exponent);
        mpfr_set_str(v, text.toLatin1().constData(), 10, nearest);
    }
    Number(const Number &) = delete;
    Number &operator=(const Number &) = delete;
    ~Number() { mpfr_clear(v); }

    Result format(mpfr_rnd_t rounding = nearest) const {
        if (!mpfr_number_p(v)) return {{}, Error::Undefined};
        if (mpfr_zero_p(v)) return {"0"};
        mpfr_exp_t exponent;
        char buffer[digits + 3];
        mpfr_get_str(buffer, &exponent, 10, digits, v, rounding);
        if (exponent < -9999) return {{}, Error::Underflow};
        if (exponent > 10001) return {{}, Error::Overflow};
        QString mantissa = QString::fromLatin1(buffer);
        const bool negative = mantissa.startsWith('-');
        if (negative) mantissa.remove(0, 1);
        mantissa = standardText(mantissa, exponent, digits);
        return {negative ? "-" + mantissa : mantissa};
    }
};

mpq_class coefficient(QString text);

// A binary approximation can land on either side of an exact decimal
// midpoint. Only check the rational operands if the guard digit could be 5.
template<typename Exact>
mpfr_rnd_t decimalRounding(mpfr_srcptr result, Exact exactValue) {
    char buffer[digits + 3];
    mpfr_exp_t exponent;
    mpfr_get_str(buffer, &exponent, 10, digits + 1, result, nearest);
    const char *mantissa = buffer + (buffer[0] == '-');
    if (mantissa[digits] != '5') return nearest;

    const auto exact = exactValue();
    const auto midpoint = coefficient(QString::fromLatin1(mantissa) + "e" + QString::number(exponent - digits - 1));
    const int side = cmp(abs(exact), midpoint);
    const bool odd = (mantissa[digits - 1] - '0') % 2;
    return side > 0 || (side == 0 && odd) ? MPFR_RNDA : MPFR_RNDZ;
}

mpfr_rnd_t arithmeticRounding(const QString &key, const QString &y, const QString &x, mpfr_srcptr result) {
    return decimalRounding(result, [&] {
        mpq_class exact = coefficient(y);
        const auto operand = coefficient(x);
        if (key == "+") exact += operand;
        else if (key == "-") exact -= operand;
        else if (key == "*") exact *= operand;
        else exact /= operand;
        return exact;
    });
}
}

static quint64 wordMask(int bits) {
    return ~quint64(0) >> (64 - bits);
}

// Input has already passed syntax validation. Unsigned overflow keeps the low
// 64 bits, including when converting a full-precision DEC integer.
static quint64 word(const QString &value, int bits, int base = 10) {
    quint64 n = 0;
    for (QChar c : value) {
        if (c == '-' || c == '+') continue;
        const int digit = c.isDigit() ? c.digitValue() : c.toUpper().unicode() - 'A' + 10;
        n = n * base + digit;
    }
    return (value.startsWith('-') ? -n : n) & wordMask(bits);
}

Decimal::Result Decimal::parse(const QString &text, int base, bool integer) {
    if (integer || base != 10) {
        static const QRegularExpression binary("\\A[+-]?[01]+\\z");
        static const QRegularExpression octal("\\A[+-]?[0-7]+\\z");
        static const QRegularExpression hex("\\A[+-]?[0-9A-Fa-f]+\\z");
        static const QRegularExpression decimal("\\A[+-]?[0-9]+\\z");
        const auto &pattern = base == 2 ? binary : base == 8 ? octal : base == 10 ? decimal : hex;
        if ((base != 2 && base != 8 && base != 10 && base != 16) || text.size() > 100
                || !pattern.match(text).hasMatch())
            return {{}, Error::InvalidNumber};
        return {QString::number(word(text, maxBits, base))};
    }
    static const QRegularExpression syntax(
        "\\A[+-]?(?:[0-9]+(?:\\.[0-9]*)?|\\.[0-9]+)(?:[eE][+-]?[0-9]{1,5})?\\z");
    if (text.size() > 100 || !syntax.match(text).hasMatch()) return {{}, Error::InvalidNumber};
    return Number(text).format();
}

Decimal::ComplexResult Decimal::parseComplex(const QString &text) {
    const auto comma = text.indexOf(',');
    if (comma < 2 || !text.startsWith('(') || !text.endsWith(')')) return {{}, {}, Error::InvalidNumber};
    const auto r = parse(text.sliced(1, comma - 1));
    const auto i = parse(text.sliced(comma + 1, text.size() - comma - 2));
    return {r.value, i.value, r.error == Error::None ? i.error : r.error};
}

static bool isInteger(const QString &value) {
    return !value.contains('.') && !value.contains('e');
}

QString Decimal::integerText(const QString &value, int base, int bits) {
    if (!isInteger(value)) return {};
    return QString::number(word(value, bits), base).toUpper();
}

QString Decimal::toWord(const QString &value, int bits) {
    Number n(value), modulus;
    if (mpfr_sgn(n.v) < 0) return "0";
    mpfr_round(n.v, n.v);
    mpfr_set_ui_2exp(modulus.v, 1, bits, nearest);
    mpfr_fmod(n.v, n.v, modulus.v, nearest);
    return n.format().value;
}

int Decimal::roundedSize(const QString &value, int maximum) {
    Number n(value);
    mpfr_round(n.v, n.v);
    if (mpfr_cmp_ui(n.v, 1) < 0 || mpfr_cmp_ui(n.v, maximum) > 0) return 0;
    return mpfr_get_ui(n.v, nearest);
}

int Decimal::bitArity(const QString &key) {
    static const QStringList unary{"not", "popcount", "maskl", "maskr"};
    static const QStringList binary{"and", "or", "xor", "nand", "nor", "bset", "bclr",
                                    "btst", "shl", "shr", "asr", "rol", "ror"};
    return unary.contains(key) ? 1 : binary.contains(key) ? 2 : 0;
}

Decimal::Result Decimal::calculateBits(const QString &key, const QString &x, const QString &y, int bits) {
    if (!isInteger(x) || !isInteger(y)) return {{}, Error::IntegerRequired};
    const quint64 mask = wordMask(bits);
    const quint64 a = word(x, bits), b = word(y, bits);
    auto result = [mask](quint64 n) -> Result { return {QString::number(n & mask)}; };
    if (key == "and") return result(b & a);
    if (key == "or") return result(b | a);
    if (key == "xor") return result(b ^ a);
    if (key == "nand") return result(~(b & a));
    if (key == "nor") return result(~(b | a));
    if (key == "not") return result(~a);
    if (key == "popcount") return result(qPopulationCount(a));

    // Counts are parameters, so never truncate them to the operand width.
    bool ok;
    const quint64 count = x.toULongLong(&ok);
    const bool bit = key == "bset" || key == "bclr" || key == "btst";
    if (bit) {
        if (!ok || count >= quint64(bits)) return {{}, Error::InvalidBit};
        const quint64 flag = quint64(1) << count;
        if (key == "bset") return result(b | flag);
        if (key == "bclr") return result(b & ~flag);
        return result((b & flag) != 0);
    }
    if (!ok) return {{}, Error::InvalidCount};
    if (key == "rol" || key == "ror") {
        const int n = count % bits;
        if (!n) return result(b);
        const int left = key == "rol" ? n : bits - n;
        return result((b << left) | (b >> (bits - left)));
    }
    if (key == "maskl" || key == "maskr") {
        if (count > quint64(bits)) return {{}, Error::InvalidCount};
        if (!count) return result(0);
        return result(key == "maskl" ? mask << (bits - count) : wordMask(count));
    }
    // Avoid shifting by 64 and sign-extend from the selected high bit.
    const bool negative = key == "asr" && (b & (quint64(1) << (bits - 1)));
    if (count >= quint64(bits)) return result(negative ? mask : 0);
    if (key == "shl") return result(b << count);
    return result((b >> count) | (negative ? mask ^ (mask >> count) : 0));
}

Decimal::Result Decimal::calculateWord(const QString &key, const QString &x, const QString &y,
                                       int bits, unsigned long turn) {
    const auto a = isInteger(x) ? QString::number(word(x, bits)) : x;
    const auto b = isInteger(y) ? QString::number(word(y, bits)) : y;
    if (!isInteger(x) || !isInteger(y)) return calculate(key, a, b, turn);
    const quint64 operand = a.toULongLong();
    if (key == "/") {
        if (!operand) return {{}, Error::DivisionByZero};
        return {QString::number(b.toULongLong() / operand)};
    }
    if (key == "^") {
        quint64 power = 1, factor = b.toULongLong();
        for (auto n = operand; n; n >>= 1) {
            if (n & 1) power *= factor;
            factor *= factor;
        }
        return {QString::number(power & wordMask(bits))};
    }
    auto result = calculate(key, a, b, turn);
    if (result.error == Error::None && isInteger(result.value))
        result.value = QString::number(word(result.value, bits));
    return result;
}

// Round from the stored decimal digits so halfway cases like 1.005 are stable.
static QString notationText(const QString &value, int mode, int precision) {
    const int places = mode == 0 ? 0 : precision;
    const bool negative = value.startsWith('-');
    QString mantissa = value.mid(negative ? 1 : 0).section('e', 0, 0);
    int power = value.section('e', 1).toInt() + mantissa.section('.', 0, 0).size() - 1;
    mantissa.remove('.');
    while (mantissa.size() > 1 && mantissa.startsWith('0')) {
        mantissa.remove(0, 1);
        --power;
    }
    // Fixed notation falls back to scientific rather than showing a false zero.
    if (mode == 1 && (power < -places || power + places >= 20)) mode = 2;
    int exponent = mode == 1 ? 0 : mode == 2 ? power : power - ((power % 3 + 3) % 3);
    const int keep = mode == 0 ? precision : power - exponent + 1 + places;
    const bool roundUp = mantissa.size() > keep && mantissa.at(keep) >= '5';
    mantissa = mantissa.leftJustified(keep, '0', true);
    if (roundUp) {
        int i = keep - 1;
        while (i >= 0 && mantissa[i] == '9') mantissa[i--] = '0';
        if (i >= 0) mantissa[i] = QChar(mantissa.at(i).unicode() + 1);
        else {
            mantissa.prepend('1');
            const int shift = mode == 2 ? 1 : mode == 3 && mantissa.size() - places > 3 ? 3 : 0;
            mantissa.chop(shift);
            exponent += shift;
        }
    }
    if (mode == 0) {
        const int carry = mantissa.size() - keep;
        mantissa = standardText(mantissa, power + 1 + carry, precision);
        return negative ? "-" + mantissa : mantissa;
    }
    mantissa = mantissa.rightJustified(places + 1, '0');
    if (places) mantissa.insert(mantissa.size() - places, '.');
    if (mode != 1) mantissa += "e" + QString(exponent >= 0 ? "+" : "") + QString::number(exponent);
    return negative ? "-" + mantissa : mantissa;
}

static QString punctuate(QString text, bool group, bool swap) {
    const int end = text.section('e', 0, 0).section('.', 0, 0).size();
    if (swap) text.replace('.', ',');
    if (group) {
        for (int i = end - 3; i > int(text.startsWith('-')); i -= 3)
            text.insert(i, swap ? '.' : ',');
    }
    return text;
}

QString Decimal::display(const QString &value, int mode, int precision, bool group, bool swap) {
    return punctuate(notationText(value, mode, precision), group, swap);
}

// Align both decimal points before division. Binary fmod(0.3, 0.1) can
// otherwise leave nearly 0.1 instead of zero.
static Result modulo(const QString &y, const QString &x) {
    auto scale = [](const QString &s) {
        return s.section('e', 1).toInt() - int(s.section('e', 0, 0).section('.', 1).size());
    };
    const int common = qMin(scale(x), scale(y));
    auto integer = [&](const QString &s) {
        return s.section('e', 0, 0).remove('.') + "e" + QString::number(scale(s) - common);
    };
    Number a(integer(y)), b(integer(x)), unit("1e" + QString::number(common)), r;
    mpfr_set_prec(r.v, mpfr_get_prec(b.v));
    mpfr_fmod(r.v, a.v, b.v, nearest);
    if (!mpfr_zero_p(r.v) && mpfr_sgn(r.v) != mpfr_sgn(b.v)) mpfr_add(r.v, r.v, b.v, nearest);
    mpfr_mul(r.v, r.v, unit.v, nearest);
    return r.format();
}
QString Decimal::pi() {
    Number p;
    mpfr_const_pi(p.v, nearest);
    return p.format().value;
}

QString Decimal::tau() {
    Number t;
    mpfr_const_pi(t.v, nearest);
    mpfr_mul_ui(t.v, t.v, 2, nearest);
    return t.format().value;
}

QString Decimal::phi() {
    Number p;
    mpfr_sqrt_ui(p.v, 5, nearest);
    mpfr_add_ui(p.v, p.v, 1, nearest);
    mpfr_div_ui(p.v, p.v, 2, nearest);
    return p.format().value;
}

static int quarterTurn(const Number &x, const QString &value) {
    // Only snap exact decimal matches to a quarter turn. A tolerance
    // would make valid tangents near the poles indistinguishable from errors.
    if (mpfr_cmpabs_ui(x.v, 1000000000) < 0) {
        Number quarter, turns, candidate;
        mpfr_const_pi(quarter.v, nearest);
        mpfr_div_ui(quarter.v, quarter.v, 2, nearest);
        mpfr_div(turns.v, x.v, quarter.v, nearest);
        const long n = mpfr_get_si(turns.v, nearest);
        // A directly rounded turn (tau) can differ from twice stored pi.
        const auto matches = [&](const Number &unit, unsigned divisor) {
            mpfr_mul_si(candidate.v, unit.v, n, nearest);
            mpfr_div_ui(candidate.v, candidate.v, divisor, nearest);
            return candidate.format().value == value;
        };
        if (matches(quarter, 1) || matches(Number(quarter.format().value), 1)
            || matches(Number(Decimal::pi()), 2)) {
            return int((n % 4 + 4) % 4);
        }
    }
    return -1;
}

Decimal::Result Decimal::calculate(const QString &key, const QString &value, const QString &base, unsigned long turn) {
    Number x(value), result;
    auto r = result.v;
    mpfr_clear_flags();
    if ((key == "/" || key == "inv" || key == "mod") && mpfr_zero_p(x.v))
        return {{}, Error::DivisionByZero};
    if (key == "sqrt" && mpfr_sgn(x.v) < 0) return {{}, Error::NegativeSquareRoot};
    if ((key == "ln" || key == "log") && mpfr_sgn(x.v) <= 0) return {{}, Error::LogArgument};
    if ((key == "asin" || key == "acos") && mpfr_cmpabs_ui(x.v, 1) > 0) return {{}, Error::InverseTrig};
    if (key == "acosh" && mpfr_cmp_ui(x.v, 1) < 0) return {{}, Error::Acosh};
    if (key == "atanh" && mpfr_cmpabs_ui(x.v, 1) >= 0) return {{}, Error::Atanh};

    if (key == "neg") mpfr_neg(r, x.v, nearest);
    else if (key == "sign") mpfr_set_si(r, mpfr_sgn(x.v), nearest);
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
        if (!mpfr_integer_p(x.v) || mpfr_sgn(x.v) < 0) return {{}, Error::Factorial};
        if (mpfr_cmp_ui(x.v, 4000) > 0) return {{}, Error::Overflow};
        mpfr_fac_ui(r, mpfr_get_ui(x.v, nearest), nearest);
    } else if (key == "sin" || key == "cos" || key == "tan") {
        const int quadrant = turn ? -1 : quarterTurn(x, value);
        if (quadrant >= 0) {
            mpfr_set_si(x.v, quadrant * 90, nearest);
            turn = 360;
        }
        if (turn) {
            if (key == "sin") mpfr_sinu(r, x.v, turn, nearest);
            else if (key == "cos") mpfr_cosu(r, x.v, turn, nearest);
            else mpfr_tanu(r, x.v, turn, nearest);
        } else {
            if (key == "sin") mpfr_sin(r, x.v, nearest);
            else if (key == "cos") mpfr_cos(r, x.v, nearest);
            else mpfr_tan(r, x.v, nearest);
        }
    } else if (key == "asin") {
        if (turn) mpfr_asinu(r, x.v, turn, nearest);
        else mpfr_asin(r, x.v, nearest);
    } else if (key == "acos") {
        if (turn) mpfr_acosu(r, x.v, turn, nearest);
        else mpfr_acos(r, x.v, nearest);
    } else if (key == "atan") {
        if (turn) mpfr_atanu(r, x.v, turn, nearest);
        else mpfr_atan(r, x.v, nearest);
    } else {
        Number y(base);
        if (key == "+") mpfr_add(r, y.v, x.v, nearest);
        else if (key == "-") mpfr_sub(r, y.v, x.v, nearest);
        else if (key == "*") mpfr_mul(r, y.v, x.v, nearest);
        else if (key == "/") mpfr_div(r, y.v, x.v, nearest);
        else if (key == "^") mpfr_pow(r, y.v, x.v, nearest);
        else if (key == "comb" || key == "perm") {
            if (!mpfr_integer_p(x.v) || !mpfr_integer_p(y.v) || mpfr_sgn(x.v) < 0 ||
                mpfr_cmp(x.v, y.v) > 0 || mpfr_cmp_ui(y.v, 150) > 0)
                return {{}, Error::InvalidCount};
            const auto n = mpfr_get_ui(y.v, nearest), k = mpfr_get_ui(x.v, nearest);
            mpz_class count;
            mpz_bin_uiui(count.get_mpz_t(), n, k);
            if (key == "perm")
                for (unsigned long i = 2; i <= k; ++i) count *= i;
            mpfr_set_z(r, count.get_mpz_t(), nearest);
        } else if (key == "mod") return modulo(base, value);
        else if (key == "logx") {
            if (mpfr_sgn(x.v) <= 0 || mpfr_cmp_ui(x.v, 1) == 0) return {{}, Error::LogBase};
            if (mpfr_sgn(y.v) <= 0) return {{}, Error::LogArgument};
            mpfr_log(r, y.v, nearest);
            mpfr_log(x.v, x.v, nearest);
            mpfr_div(r, r, x.v, nearest);
        } else if (key == "root") {
            if (mpfr_zero_p(x.v)) return {{}, Error::ZeroDegree};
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
    if (key == "tan" && !mpfr_number_p(r)) return {{}, Error::Tangent};
    if (key == "root" && mpfr_nan_p(r)) return {{}, Error::InvalidRoot};
    if (mpfr_divby0_p()) return {{}, Error::DivisionByZero};
    if (mpfr_overflow_p()) return {{}, Error::Overflow};
    if (mpfr_underflow_p()) return {{}, Error::Underflow};
    if (key == "+" || key == "-" || key == "*" || key == "/")
        return result.format(arithmeticRounding(key, base, value, r));
    return result.format();
}

namespace {
// Bound both pasted fractions and repeated exact operations such as squaring.
constexpr int fractionDigits = 256;

Decimal::Fraction reduced(const mpq_class &q, bool timesPi) {
    auto numerator = QString::fromStdString(q.get_num().get_str());
    const auto denominator = QString::fromStdString(q.get_den().get_str());
    if (numerator.size() - numerator.startsWith('-') > fractionDigits || denominator.size() > fractionDigits)
        return {{}, {}, Error::Overflow};
    Number value;
    mpfr_set_q(value.v, q.get_mpq_t(), nearest);
    if (timesPi && q != 0) {
        Number p;
        mpfr_const_pi(p.v, nearest);
        mpfr_mul(value.v, value.v, p.v, nearest);
        if (abs(q.get_num()) == 1) numerator.chop(1);
        numerator += "π";
    }
    if (denominator != "1") numerator += "/" + denominator;
    return {value.format().value, numerator};
}

// Accept canonical fraction labels and stored decimal operands. Decimal input
// is converted in base ten, without an intermediate floating-point rounding.
mpq_class coefficient(QString text) {
    if (text.contains("π")) {
        text.remove("π");
        if (text.isEmpty() || text.startsWith('/')) text.prepend('1');
        if (text == "-" || text.startsWith("-/")) text.insert(1, '1');
    }
    if (text.contains('/')) return mpq_class(text.toStdString(), 10);
    int exponent = text.section('e', 1).toInt();
    text = text.section('e', 0, 0);
    const int dot = text.indexOf('.');
    if (dot >= 0) {
        exponent -= text.size() - dot - 1;
        text.remove('.');
    }
    mpz_class scale;
    mpz_ui_pow_ui(scale.get_mpz_t(), 10, std::abs(exponent));
    mpq_class q(text.toStdString(), 10);
    if (exponent < 0) q /= scale;
    else q *= scale;
    return q;
}
}

Decimal::Result Decimal::magnitude(const QString &real, const QString &imaginary) {
    Number x(real), y(imaginary), radius;
    mpfr_hypot(radius.v, x.v, y.v, nearest);
    return radius.format();
}

Decimal::Result Decimal::argument(const QString &real, const QString &imaginary, unsigned long turn) {
    if (real == "0" && imaginary == "0") return {{}, Error::Undefined};
    // Stored zeros are unsigned, so atan2 selects +π on the negative real axis.
    Number x(real), y(imaginary), angle;
    if (turn) mpfr_atan2u(angle.v, y.v, x.v, turn, nearest);
    else mpfr_atan2(angle.v, y.v, x.v, nearest);
    return angle.format();
}

namespace {
Decimal::ComplexResult complexResult(const Number &real, const Number &imaginary) {
    const auto r = real.format(), i = imaginary.format();
    return {r.value, i.value, r.error == Error::None ? i.error : r.error};
}

Decimal::ComplexResult exactComplexResult(const mpq_class &real, const mpq_class &imag) {
    auto store = [](const mpq_class &coordinate) {
        Number n;
        mpfr_set_q(n.v, coordinate.get_mpq_t(), nearest);
        return n.format(decimalRounding(n.v, [&] { return coordinate; }));
    };
    const auto r = store(real), i = store(imag);
    return {r.value, i.value, r.error == Error::None ? i.error : r.error};
}

Decimal::ComplexResult integerPower(const QString &real, const QString &imaginary, const mpq_class &exponent) {
    if (exponent == 0) return {"1", "0"};
    if (real == "0" && imaginary == "0") {
        if (exponent < 0) return {{}, {}, Error::DivisionByZero};
        return {"0", "0"};
    }
    // The four axial unit values repeat exactly, even for 10,000-digit powers.
    if ((real == "0" && (imaginary == "1" || imaginary == "-1")) ||
        (imaginary == "0" && (real == "1" || real == "-1"))) {
        const int quarter = real == "1" ? 0 : imaginary == "1" ? 1 : real == "-1" ? 2 : 3;
        const auto index = quarter * mpz_fdiv_ui(exponent.get_num_mpz_t(), 4) % 4;
        static const std::array<Decimal::ComplexResult, 4> cycle{{
            {"1", "0"}, {"0", "1"}, {"-1", "0"}, {"0", "-1"}
        }};
        return cycle[index];
    }
    const mpz_class n = abs(exponent.get_num());
    const auto bits = mpz_sizeinbase(n.get_mpz_t(), 2);
    // Use exact products for small powers, including exact decimal midpoints.
    // Bound the growth of rational numerators and denominators for huge inputs.
    const auto a = coefficient(real), b = coefficient(imaginary);
    const auto width = [](const mpq_class &q) {
        return mpz_sizeinbase(q.get_num_mpz_t(), 2) + mpz_sizeinbase(q.get_den_mpz_t(), 2);
    };
    if (n * (width(a) + width(b)) <= 262144) {
        mpq_class r = a, i = b;
        auto multiply = [&](const mpq_class &u, const mpq_class &v) {
            const mpq_class next = r*u - i*v;
            i = r*v + i*u;
            r = next;
        };
        for (auto bit = bits - 1; bit > 0; --bit) {
            multiply(r, i);
            if (mpz_tstbit(n.get_mpz_t(), bit - 1)) multiply(a, b);
        }
        if (exponent < 0) {
            const mpq_class norm = r*r + i*i;
            r /= norm;
            i /= -norm;
        }
        return exactComplexResult(r, i);
    }
    Number x, y, r, i, temp;
    // Each squaring can cost a bit of precision. Keep the guard bits even
    // for large decimal exponents and never round a partial power to storage.
    for (auto *part : {&x, &y, &r, &i, &temp}) mpfr_set_prec(part->v, 512 + bits);
    mpfr_set_q(x.v, a.get_mpq_t(), nearest);
    mpfr_set_q(y.v, b.get_mpq_t(), nearest);
    if (exponent < 0) {
        mpfr_fmma(temp.v, x.v, x.v, y.v, y.v, nearest);
        mpfr_div(x.v, x.v, temp.v, nearest);
        mpfr_div(y.v, y.v, temp.v, nearest);
        mpfr_neg(y.v, y.v, nearest);
    }
    mpfr_set(r.v, x.v, nearest);
    mpfr_set(i.v, y.v, nearest);
    auto multiply = [&](const Number &a, const Number &b) {
        mpfr_fmms(temp.v, r.v, a.v, i.v, b.v, nearest);
        mpfr_fmma(i.v, r.v, b.v, i.v, a.v, nearest);
        mpfr_swap(r.v, temp.v);
    };
    for (auto bit = bits - 1; bit > 0; --bit) {
        multiply(r, i);
        if (mpz_tstbit(n.get_mpz_t(), bit - 1)) multiply(x, y);
        // The modulus is monotone in the positive partial exponent. Stop
        // well outside the decimal range before MPFR itself can overflow.
        const auto scale = mpfr_get_exp(mpfr_cmpabs(r.v, i.v) >= 0 ? r.v : i.v);
        if (scale > 34000) return {{}, {}, Error::Overflow};
        if (scale < -34000) return {{}, {}, Error::Underflow};
    }
    return complexResult(r, i);
}

// Form |z|² − 1 exactly near the unit circle, where even hypot(1, 1e-100)
// rounds to one at the normal working precision.
void logMagnitude(Number &out, const mpq_class &norm) {
    if (norm > mpq_class(1, 2) && norm < 2) {
        const mpq_class delta = norm - 1;
        mpfr_set_q(out.v, delta.get_mpq_t(), nearest);
        mpfr_log1p(out.v, out.v, nearest);
    } else {
        mpfr_set_q(out.v, norm.get_mpq_t(), nearest);
        mpfr_log(out.v, out.v, nearest);
    }
    mpfr_div_2ui(out.v, out.v, 1, nearest);
}

Decimal::ComplexResult principalPower(const QString &real, const QString &imaginary,
                                      mpq_class u, mpq_class v, bool root) {
    // z root w uses the reciprocal of the degree without a stack rounding.
    if (root) {
        const mpq_class denominator = u*u + v*v;
        if (denominator == 0) return {{}, {}, Error::ZeroDegree};
        u /= denominator;
        v /= -denominator;
    }
    if (v == 0 && u.get_den() == 1) return integerPower(real, imaginary, u);
    const auto a = coefficient(real), b = coefficient(imaginary);
    const mpq_class norm = a*a + b*b;
    if (norm == 0) {
        if (v != 0) return {{}, {}, Error::Undefined};
        if (u < 0) return {{}, {}, Error::DivisionByZero};
        return {"0", "0"};
    }

    // z^(u+iv) = exp(u log|z| − v arg z) cis(u arg z + v log|z|).
    // Budget extra bits for angle reduction with large exponents and for
    // tiny offsets from a branch cut or an exact multiple of a half-turn.
    auto width = [](const mpq_class &q) {
        return std::max(mpz_sizeinbase(q.get_num_mpz_t(), 2), mpz_sizeinbase(q.get_den_mpz_t(), 2));
    };
    const auto precision = 512 + width(a) + width(b) + width(u) + width(v);
    Number x, y, logRadius, angle, pi, scale, phase, term, r, i;
    for (auto *part : {&x, &y, &logRadius, &angle, &pi, &scale, &phase, &term, &r, &i})
        mpfr_set_prec(part->v, precision);
    mpfr_set_q(x.v, a.get_mpq_t(), nearest);
    mpfr_set_q(y.v, b.get_mpq_t(), nearest);
    logMagnitude(logRadius, norm);
    // Measure the phase in multiples of π. atan2pi gives an exact +1 on
    // the negative real axis, and sinpi/cospi preserve axial zeros.
    mpfr_atan2pi(angle.v, y.v, x.v, nearest);
    mpfr_const_pi(pi.v, nearest);
    mpfr_mul_q(scale.v, logRadius.v, u.get_mpq_t(), nearest);
    mpfr_mul_q(term.v, angle.v, v.get_mpq_t(), nearest);
    mpfr_mul(term.v, term.v, pi.v, nearest);
    mpfr_sub(scale.v, scale.v, term.v, nearest);
    mpfr_exp(scale.v, scale.v, nearest);
    if (mpfr_inf_p(scale.v)) return {{}, {}, Error::Overflow};
    if (mpfr_zero_p(scale.v)) return {{}, {}, Error::Underflow};

    mpfr_mul_q(phase.v, angle.v, u.get_mpq_t(), nearest);
    mpfr_mul_q(term.v, logRadius.v, v.get_mpq_t(), nearest);
    mpfr_div(term.v, term.v, pi.v, nearest);
    mpfr_add(phase.v, phase.v, term.v, nearest);
    mpfr_cospi(r.v, phase.v, nearest);
    mpfr_sinpi(i.v, phase.v, nearest);
    mpfr_mul(r.v, r.v, scale.v, nearest);
    mpfr_mul(i.v, i.v, scale.v, nearest);
    return complexResult(r, i);
}

// At a stored multiple of π/2, evaluate the nonzero coordinate directly.
// This keeps exact zeros and poles without treating nearby decimals as poles.
Decimal::ComplexResult quarterFunction(const QString &key, int quadrant, const Number &other) {
    const bool hyperbolic = key.endsWith('h');
    const bool odd = quadrant % 2;
    Number value;
    bool imaginary = hyperbolic;
    if (key.startsWith("tan")) {
        if (odd && mpfr_zero_p(other.v)) return {{}, {}, Error::Tangent};
        if (odd) mpfr_coth(value.v, other.v, nearest);
        else mpfr_tanh(value.v, other.v, nearest);
        imaginary = !hyperbolic;
    } else {
        const bool sine = key.startsWith("sin");
        const bool useCosh = sine == odd;
        if (useCosh) mpfr_cosh(value.v, other.v, nearest);
        else mpfr_sinh(value.v, other.v, nearest);
        // sin(x+iy) = sin x cosh y + i cos x sinh y, with analogous
        // rotations for cosine and the two hyperbolic functions.
        imaginary = hyperbolic ? odd : !useCosh;
        if ((quadrant >= 2) != (key == "cos" && odd)) mpfr_neg(value.v, value.v, nearest);
    }
    if (mpfr_inf_p(value.v)) return {{}, {}, Error::Overflow};
    const auto part = value.format();
    return {imaginary ? "0" : part.value, imaginary ? part.value : "0", part.error};
}

using ComplexOp = int (*)(mpc_ptr, mpc_srcptr, mpc_rnd_t);
const QMap<QString, ComplexOp> complexTrig{
    {"sin", mpc_sin}, {"cos", mpc_cos}, {"tan", mpc_tan},
    {"asin", mpc_asin}, {"acos", mpc_acos}, {"atan", mpc_atan},
    {"sinh", mpc_sinh}, {"cosh", mpc_cosh}, {"tanh", mpc_tanh},
    {"asinh", mpc_asinh}, {"acosh", mpc_acosh}, {"atanh", mpc_atanh}
};

Decimal::ComplexResult complexTrigResult(const QString &key, ComplexOp op,
                                         const QString &real, const QString &imaginary) {
    Number x(real), y(imaginary), r, i;
    if (!key.startsWith('a')) {
        const bool hyperbolic = key.endsWith('h');
        const int quadrant = hyperbolic ? quarterTurn(y, imaginary) : quarterTurn(x, real);
        if (quadrant >= 0) return quarterFunction(key, quadrant, hyperbolic ? x : y);
    }
    if ((key == "atan" && real == "0" && mpfr_cmpabs_ui(y.v, 1) == 0) ||
        (key == "atanh" && imaginary == "0" && mpfr_cmpabs_ui(x.v, 1) == 0))
        return {{}, {}, Error::Undefined};

    // Preserve Number's extra argument-reduction bits for large angles.
    // Canonical decimal zero becomes +0, selecting the upper/right cut lip.
    mpc_t input, output;
    mpc_init3(input, mpfr_get_prec(x.v), mpfr_get_prec(y.v));
    mpc_init2(output, mpfr_get_prec(r.v));
    mpc_set_fr_fr(input, x.v, y.v, MPC_RNDNN);
    op(output, input, MPC_RNDNN);
    mpfr_set(r.v, mpc_realref(output), nearest);
    mpfr_set(i.v, mpc_imagref(output), nearest);
    mpc_clear(output);
    mpc_clear(input);
    if (mpfr_inf_p(r.v) || mpfr_inf_p(i.v)) return {{}, {}, Error::Overflow};
    // At very large arguments MPC can round the exponentially small
    // coordinate to zero below MPFR's own exponent range.
    if ((key == "tan" && mpfr_zero_p(r.v)) || (key == "tanh" && mpfr_zero_p(i.v)))
        return {{}, {}, Error::Underflow};
    return complexResult(r, i);
}

Decimal::ComplexResult complexFunction(const QString &key, const QString &real, const QString &imaginary) {
    Number x(real), y(imaginary), r, i, temp;
    if (key == "sqrt") {
        if (real == "0" && imaginary == "0") return {"0", "0"};
        // Compute the larger component without cancellation, then use 2uv = y.
        mpfr_hypot(temp.v, x.v, y.v, nearest);
        mpfr_abs(r.v, x.v, nearest);
        mpfr_add(r.v, r.v, temp.v, nearest);
        mpfr_div_2ui(r.v, r.v, 1, nearest);
        mpfr_sqrt(r.v, r.v, nearest);
        mpfr_div(i.v, y.v, r.v, nearest);
        mpfr_div_2ui(i.v, i.v, 1, nearest);
        if (mpfr_sgn(x.v) < 0) {
            mpfr_swap(r.v, i.v);
            mpfr_abs(r.v, r.v, nearest);
            mpfr_copysign(i.v, i.v, y.v, nearest);
        }
    } else if (key == "ln") {
        if (real == "0" && imaginary == "0") return {{}, {}, Error::Undefined};
        const auto a = coefficient(real), b = coefficient(imaginary);
        logMagnitude(r, a*a + b*b);
        mpfr_atan2(i.v, y.v, x.v, nearest);
    } else {
        mpfr_exp(temp.v, x.v, nearest);
        if (mpfr_inf_p(temp.v)) return {{}, {}, Error::Overflow};
        if (mpfr_zero_p(temp.v)) return {{}, {}, Error::Underflow};
        mpfr_sin_cos(i.v, r.v, y.v, nearest);
        mpfr_mul(r.v, r.v, temp.v, nearest);
        mpfr_mul(i.v, i.v, temp.v, nearest);
    }
    return complexResult(r, i);
}
}

Decimal::ComplexResult Decimal::direction(const QString &real, const QString &imaginary) {
    if (real == "0" && imaginary == "0") return {"0", "0"};
    // Normalize before rounding or range-checking the radius. It may exceed
    // the stack's exponent limit even though the direction fits.
    Number x(real), y(imaginary), radius, u, v;
    mpfr_hypot(radius.v, x.v, y.v, nearest);
    mpfr_div(u.v, x.v, radius.v, nearest);
    mpfr_div(v.v, y.v, radius.v, nearest);
    return complexResult(u, v);
}

Decimal::ComplexResult Decimal::complexArithmetic(const QString &key, const QString &yr, const QString &yi,
                                                   const QString &xr, const QString &xi) {
    if (key == "^" || key == "root")
        return principalPower(yr, yi, coefficient(xr), coefficient(xi), key == "root");
    if (key == "sqrt" || key == "ln" || key == "exp") return complexFunction(key, xr, xi);
    if (const auto op = complexTrig.value(key)) return complexTrigResult(key, op, xr, xi);
    // Keep decimal products and exact fractions rational through cancellation.
    // Only the final coordinates pass through MPFR and the storage range checks.
    const auto c = coefficient(xr), d = coefficient(xi);
    const mpq_class a = key == "square" ? c : coefficient(yr);
    const mpq_class b = key == "square" ? d : coefficient(yi);
    mpq_class real, imag;
    if (key == "+") {
        real = a + c;
        imag = b + d;
    } else if (key == "-") {
        real = a - c;
        imag = b - d;
    } else if (key == "*" || key == "square") {
        real = a*c - b*d;
        imag = a*d + b*c;
    } else if (key == "/" || key == "inv") {
        const mpq_class scale = std::max(abs(c), abs(d));
        if (scale == 0) return {{}, {}, Error::DivisionByZero};
        const mpq_class u = c / scale, v = d / scale;
        const mpq_class denominator = c*u + d*v;
        real = (a*u + b*v) / denominator;
        imag = (b*u - a*v) / denominator;
    } else if (key == "neg" || key == "conj") {
        real = key == "neg" ? -c : c;
        imag = -d;
    } else return {{}, {}, Error::InvalidNumber};

    return exactComplexResult(real, imag);
}

Decimal::Fraction Decimal::parseFraction(const QString &text) {
    static const QRegularExpression syntax(R"(\A([+-]?)([0-9]*)(π?)(?:/([+-]?[0-9]+))?\z)");
    const auto m = syntax.match(text);
    if (!m.hasMatch() || (m.captured(2).isEmpty() && m.captured(3).isEmpty()) ||
        m.capturedLength(2) > fractionDigits || m.capturedLength(4) > fractionDigits + 1)
        return {{}, {}, Error::InvalidNumber};
    auto integer = [](QString digits) {
        digits.remove('+');
        return mpz_class(digits.isEmpty() ? "1" : digits.toStdString(), 10);
    };
    mpq_class q(integer(m.captured(2)), integer(m.captured(4)));
    if (q.get_den() == 0) return {{}, {}, Error::DivisionByZero};
    q.canonicalize();
    if (m.captured(1) == "-") q = -q;
    return reduced(q, !m.captured(3).isEmpty());
}

Decimal::Fraction Decimal::approximate(const QString &decimal, bool timesPi) {
    Number value(decimal);
    if (timesPi) {
        Number p;
        mpfr_const_pi(p.v, nearest);
        mpfr_div(value.v, value.v, p.v, nearest);
    }
    // Continued-fraction convergents. Stop at a simple match or the denominator limit.
    mpq_class target;
    mpfr_get_q(target.get_mpq_t(), value.v);
    mpz_class a = abs(target.get_num()), b = target.get_den();
    mpz_class p0 = 0, p1 = 1, q0 = 1, q1 = 0;
    while (b != 0) {
        const mpz_class k = a / b;
        const mpz_class q = k * q1 + q0;
        if (q > 1000000) break;
        const mpz_class p = k * p1 + p0;
        p0 = p1; p1 = p;
        q0 = q1; q1 = q;
        if (abs(mpq_class(p, q) - abs(target)) * 10000000000UL <= abs(target)) break;
        a %= b;
        a.swap(b);
    }
    if (p1 == 0 && target != 0) return {{}, {}, Error::Underflow};
    if (target < 0) p1 = -p1;
    auto result = reduced(mpq_class(p1, q1), timesPi);
    if (result.error == Error::None && result.decimal != decimal) {
        result.label.prepend("≈");
        result.decimal = decimal;
    }
    return result;
}

bool Decimal::compare(const QString &key, const QString &y, const QString &x) {
    const int order = cmp(coefficient(y), coefficient(x));
    if (key == "==") return order == 0;
    if (key == "≠" || key == "!=") return order != 0;
    if (key == "≤" || key == "<=") return order <= 0;
    if (key == "≥" || key == ">=") return order >= 0;
    return key == "<" ? order < 0 : order > 0;
}

Decimal::Fraction Decimal::fractionOperation(const QString &key, const QString &x, const QString &y) {
    // Empty result delegates non-rational operations to the decimal engine.
    const bool xp = x.contains("π"), yp = y.contains("π");
    const auto a = coefficient(x);
    const auto b = coefficient(y);
    if ((key == "/" || key == "inv") && a == 0) return {{}, {}, Error::DivisionByZero};
    if (key == "abs") return reduced(abs(a), xp);
    if (key == "neg") return reduced(-a, xp);
    if (key == "inv" && !xp) return reduced(1 / a, false);
    if (key == "square" && !xp) return reduced(a * a, false);
    if (key == "+" && xp == yp) return reduced(b + a, xp);
    if (key == "-" && xp == yp) return reduced(b - a, xp);
    if (key == "*" && !(xp && yp)) return reduced(b * a, xp || yp);
    if (key == "/" && (!xp || yp)) return reduced(b / a, yp && !xp);
    return {};
}

namespace {
// Round only after cancellation, even when a single product is out of range.
Decimal::Fraction productResult(const mpq_class &value, bool exact) {
    if (exact) return reduced(value, false);
    Number result;
    mpfr_set_q(result.v, value.get_mpq_t(), nearest);
    const auto r = result.format(decimalRounding(result.v, [&] { return value; }));
    return {r.value, {}, r.error};
}
}

Decimal::ComplexResult Decimal::complexDot(const QStringList &y, const QStringList &x, bool difference) {
    mpq_class real, imag;
    for (int i = 0; i < y.size(); i += 2) {
        const auto a = coefficient(y[i]), b = coefficient(y[i + 1]);
        const auto c = coefficient(x[i]), d = coefficient(x[i + 1]);
        const int sign = difference && i ? -1 : 1;
        real += sign * (a*c - b*d);
        imag += sign * (a*d + b*c);
    }
    return exactComplexResult(real, imag);
}

Decimal::Fraction Decimal::dotProduct(const QStringList &y, const QStringList &x) {
    Q_ASSERT(y.size() == x.size());
    mpq_class sum;
    bool exact = false;
    for (int i = 0; i < y.size(); ++i) {
        sum += coefficient(y[i]) * coefficient(x[i]);
        exact |= y[i].contains('/') || x[i].contains('/');
    }
    return productResult(sum, exact);
}

namespace {
using Row = std::vector<mpq_class>;
using Matrix = std::vector<Row>;

mpq_class inner(const Row &a, const Row &b) {
    return std::inner_product(a.begin(), a.end(), b.begin(), mpq_class{});
}

void addMultiple(Row &target, const Row &source, const mpq_class &scale) {
    for (size_t i = 0; i < target.size(); ++i) target[i] += scale * source[i];
}

// Project onto the column space, then solve the independent equations
// in the row space. This selects the minimum-norm least-squares solution
// even when A has deficient rank. Exact projections need no rank tolerance.
Matrix leastSquares(const Matrix &a, const Matrix &b) {
    const auto m = a.size(), n = a.front().size(), p = b.front().size();
    Matrix basis, equations, targets;
    Matrix x(n, Row(p));
    for (size_t j = 0; j < n && basis.size() < m; ++j) {
        Row q(m);
        for (size_t i = 0; i < m; ++i) q[i] = a[i][j];
        for (const auto &v : basis) addMultiple(q, v, -inner(q, v) / inner(v, v));
        if (inner(q, q) == 0) continue;

        // qᵀ A x = qᵀ b. Apply each row operation to both sides.
        Row row(n), rhs(p);
        for (size_t i = 0; i < m; ++i) {
            addMultiple(row, a[i], q[i]);
            addMultiple(rhs, b[i], q[i]);
        }
        for (size_t i = 0; i < equations.size(); ++i) {
            const auto &v = equations[i];
            const mpq_class scale = -inner(row, v) / inner(v, v);
            addMultiple(row, v, scale);
            addMultiple(rhs, targets[i], scale);
        }
        const auto norm2 = inner(row, row);
        for (size_t k = 0; k < n; ++k) addMultiple(x[k], rhs, row[k] / norm2);
        basis.push_back(std::move(q));
        equations.push_back(std::move(row));
        targets.push_back(std::move(rhs));
    }
    return x;
}

// The GX defines COND using the induced 1-norm (maximum column sum).
mpq_class columnNorm(const Matrix &a) {
    Row sums(a.front().size());
    for (const auto &row : a)
        for (size_t j = 0; j < row.size(); ++j) sums[j] += abs(row[j]);
    return *std::max_element(sums.begin(), sums.end());
}

// One-sided Jacobi SVD. Rotate pairs of columns until orthogonal, then
// their lengths are the singular values. Transpose wide inputs so there
// are at most 32 columns under the 1,024-cell limit.
using Numbers = std::vector<Number>;

Numbers singularValues(const Matrix &a, Numbers &columns, Numbers &right) {
    const auto m = std::max(a.size(), a.front().size());
    const auto n = std::min(a.size(), a.front().size());
    Numbers values(n);
    for (size_t i = 0; i < right.size(); ++i)
        mpfr_set_ui(right[i].v, i / n == i % n, nearest);
    for (size_t j = 0; j < n; ++j)
        for (size_t i = 0; i < m; ++i) {
            const auto &cell = m == a.size() ? a[i][j] : a[j][i];
            mpfr_set_q(columns[j * m + i].v, cell.get_mpq_t(), nearest);
        }

    auto dot = [&](Number &sum, size_t p, size_t q) {
        mpfr_set_zero(sum.v, 1);
        for (size_t i = 0; i < m; ++i)
            mpfr_fma(sum.v, columns[p * m + i].v, columns[q * m + i].v, sum.v, nearest);
    };
    // Bound cancellation by the input columns that actually participate
    // in each rotation. An isolated tiny diagonal entry keeps its own scale.
    Numbers norms(right.empty() ? 0 : n);
    for (size_t j = 0; j < norms.size(); ++j) {
        dot(norms[j], j, j);
        mpfr_sqrt(norms[j].v, norms[j].v, nearest);
    }
    Number aa, bb, ab, delta, t, cosine, sine, tmp;
    auto rotate = [&](Numbers &data, size_t rows, size_t p, size_t q) {
        for (size_t i = 0; i < rows; ++i) {
            auto x = data[p * rows + i].v;
            auto y = data[q * rows + i].v;
            mpfr_fmms(tmp.v, cosine.v, x, sine.v, y, nearest);
            mpfr_fmma(delta.v, sine.v, x, cosine.v, y, nearest);
            mpfr_swap(x, tmp.v);
            mpfr_swap(y, delta.v);
        }
    };
    for (int sweep = 0; sweep < 64; ++sweep) {
        bool changed = false;
        for (size_t p = 0; p < n; ++p) {
            for (size_t q = p + 1; q < n; ++q) {
                dot(ab, p, q);
                if (mpfr_zero_p(ab.v)) continue;
                dot(aa, p, p);
                dot(bb, q, q);
                // Skip pairs whose normalized inner product is below 2^-448.
                mpfr_mul(tmp.v, aa.v, bb.v, nearest);
                mpfr_sqrt(tmp.v, tmp.v, nearest);
                mpfr_div_2ui(tmp.v, tmp.v, 448, nearest);
                if (mpfr_cmpabs(ab.v, tmp.v) <= 0) continue;
                changed = true;
                // Use the smaller rotation, avoiding cancellation in t.
                mpfr_sub(delta.v, bb.v, aa.v, nearest);
                mpfr_mul_2ui(ab.v, ab.v, 1, nearest);
                mpfr_hypot(tmp.v, delta.v, ab.v, nearest);
                mpfr_copysign(tmp.v, tmp.v, delta.v, nearest);
                mpfr_add(tmp.v, tmp.v, delta.v, nearest);
                mpfr_div(t.v, ab.v, tmp.v, nearest);
                mpfr_set_ui(tmp.v, 1, nearest);
                mpfr_hypot(tmp.v, tmp.v, t.v, nearest);
                mpfr_ui_div(cosine.v, 1, tmp.v, nearest);
                mpfr_mul(sine.v, cosine.v, t.v, nearest);
                rotate(columns, m, p, q);
                if (!right.empty()) rotate(right, n, p, q);
            }
        }
        if (!changed) break;
    }
    for (size_t j = 0; j < n; ++j) {
        dot(aa, j, j);
        mpfr_sqrt(values[j].v, aa.v, nearest);
        if (!right.empty()) {
            mpfr_set_zero(bb.v, 1);
            for (size_t i = 0; i < n; ++i) {
                mpfr_abs(tmp.v, right[j * n + i].v, nearest);
                mpfr_fma(bb.v, tmp.v, norms[i].v, bb.v, nearest);
            }
            mpfr_div_2ui(bb.v, bb.v, 448, nearest);
            if (mpfr_less_p(values[j].v, bb.v)) mpfr_set_zero(values[j].v, 1);
        }
    }
    return values;
}

int numericalRank(const Matrix &a) {
    Numbers columns(a.size() * a.front().size()), right;
    const auto values = singularValues(a, columns, right);
    const auto &largest = *std::max_element(values.begin(), values.end(), [](const Number &x, const Number &y) {
        return mpfr_less_p(x.v, y.v);
    });
    // Default HP flag −54. Compare after scaling up to avoid rounding
    // the decimal cutoff itself to a binary fraction.
    // Keep a boundary tie from changing sides under uniform rescaling.
    // This guard is far below the 64 stored decimal digits.
    Number scale("1e14"), scaled, boundary;
    mpfr_div_2ui(boundary.v, largest.v, 400, nearest);
    mpfr_add(boundary.v, largest.v, boundary.v, nearest);
    int rank = 0;
    for (const auto &value : values) {
        mpfr_mul(scaled.v, value.v, scale.v, nearest);
        if (mpfr_greater_p(scaled.v, boundary.v)) ++rank;
    }
    return rank;
}

// RREF uses a separate scale for each column, unlike the global cutoff
// on singular values in RANK. Retain a small column if it stands alone.
void cleanColumns(Matrix &a) {
    static const mpq_class scale("100000000000000");
    for (size_t j = 0; j < a.front().size(); ++j) {
        mpq_class largest;
        for (const auto &row : a)
            if (abs(row[j]) > largest) largest = abs(row[j]);
        for (auto &row : a)
            if (abs(row[j]) * scale <= largest) row[j] = 0;
    }
}

void rowReduce(Matrix &a) {
    cleanColumns(a);
    size_t r = 0;
    for (size_t j = 0; j < a.front().size() && r < a.size(); ++j) {
        size_t pivot = r;
        for (size_t i = r + 1; i < a.size(); ++i)
            if (abs(a[i][j]) > abs(a[pivot][j])) pivot = i;
        if (a[pivot][j] == 0) continue;
        a[r].swap(a[pivot]);
        const mpq_class divisor = a[r][j];
        for (auto &cell : a[r]) cell /= divisor;
        for (size_t i = 0; i < a.size(); ++i)
            if (i != r && a[i][j] != 0) addMultiple(a[i], a[r], -a[i][j]);
        ++r;
    }
    cleanColumns(a);
}

// Partial pivoting. Apply elimination to all right-hand sides together.
// With no right-hand sides only the determinant is needed.
mpq_class eliminate(Matrix &a, Matrix &b) {
    mpq_class det = 1;
    const auto n = a.size();
    for (size_t j = 0; j < n; ++j) {
        size_t pivot = j;
        for (size_t i = j + 1; i < n; ++i)
            if (abs(a[i][j]) > abs(a[pivot][j])) pivot = i;
        if (a[pivot][j] == 0) return 0;
        if (pivot != j) {
            a[j].swap(a[pivot]);
            b[j].swap(b[pivot]);
            det = -det;
        }
        det *= a[j][j];
        for (size_t i = j + 1; i < n; ++i) {
            if (a[i][j] == 0) continue;
            const mpq_class scale = -a[i][j] / a[j][j];
            for (size_t k = j + 1; k < n; ++k) a[i][k] += scale * a[j][k];
            addMultiple(b[i], b[j], scale);
        }
    }
    if (b.front().empty()) return det;
    for (size_t i = n; i-- > 0;) {
        for (size_t j = i + 1; j < n; ++j) addMultiple(b[i], b[j], -a[i][j]);
        for (auto &value : b[i]) value /= a[i][i];
    }
    return det;
}
}

// Realification preserves the Euclidean norm, including for rank-deficient
// least squares. Keep both blocks rational until the final coordinate pair.
QList<Decimal::ComplexResult> Decimal::complexSystem(const QString &key, const QStringList &cells,
                                                      int n, const QStringList &rhs) {
    const int m = cells.size() / (2 * n);
    const int p = key == "inv" ? n : rhs.size() / (2 * m);
    Matrix a(2*m, Row(2*n)), b(2*m, Row(p));
    for (int i = 0; i < m; ++i) {
        for (int j = 0; j < n; ++j) {
            const int k = 2 * (i*n + j);
            a[i][j] = a[i+m][j+n] = coefficient(cells[k]);
            a[i+m][j] = coefficient(cells[k+1]);
            a[i][j+n] = -a[i+m][j];
        }
        if (key == "inv") b[i][i] = 1;
    }
    for (int k = 0; k < rhs.size()/2; ++k) {
        b[k/p][k%p] = coefficient(rhs[2*k]);
        b[k/p+m][k%p] = coefficient(rhs[2*k+1]);
    }
    if (key == "trace" || key == "det") {
        // The real block determinant loses the phase. Eliminate complex
        // rows directly in the first n columns of the two blocks.
        mpq_class r = key == "det" ? 1 : 0, t;
        for (int j = 0; j < n; ++j) {
            if (key == "trace") {
                r += a[j][j];
                t += a[j+m][j];
                continue;
            }
            int pivot = j;
            while (pivot < m && a[pivot][j] == 0 && a[pivot+m][j] == 0) ++pivot;
            if (pivot == m) return {exactComplexResult(0, 0)};
            if (pivot != j) {
                a[j].swap(a[pivot]);
                a[j+m].swap(a[pivot+m]);
                r = -r;
                t = -t;
            }
            const auto &x = a[j][j], &y = a[j+m][j];
            const mpq_class real = r*x - t*y, norm = x*x + y*y;
            t = r*y + t*x;
            r = real;
            for (int i = j+1; i < m; ++i) {
                const mpq_class u = (a[i][j]*x + a[i+m][j]*y)/norm;
                const mpq_class v = (a[i+m][j]*x - a[i][j]*y)/norm;
                for (int k = j+1; k < n; ++k) {
                    a[i][k] -= u*a[j][k] - v*a[j+m][k];
                    a[i+m][k] -= v*a[j][k] + u*a[j+m][k];
                }
            }
        }
        return {exactComplexResult(r, t)};
    }
    if (key == "lsq") b = leastSquares(a, b);
    else if (eliminate(a, b) == 0) return {};
    QList<ComplexResult> result;
    for (int i = 0; i < n; ++i)
        for (int j = 0; j < p; ++j)
            result.append(exactComplexResult(b[i][j], b[i+n][j]));
    return result;
}

// The backend checks dimensions and work limits. An empty result denotes
// a singular square solve. Round only when publishing each stack value.
QList<Decimal::Fraction> Decimal::linearSystem(const QString &key, const QStringList &cells,
                                              int n, const QStringList &rhs) {
    const int m = cells.size() / n;
    const int p = (key == "inv" || key == "cond") ? n : rhs.size() / m;
    bool exact = false;
    Matrix a(m, Row(n)), b(m, Row(p));
    for (int i = 0; i < cells.size(); ++i) {
        exact |= cells[i].contains('/');
        a[i / n][i % n] = coefficient(cells[i]);
    }
    for (int i = 0; i < rhs.size(); ++i) {
        exact |= rhs[i].contains('/');
        b[i / p][i % p] = coefficient(rhs[i]);
    }
    if (key == "trace") {
        mpq_class sum;
        for (int i = 0; i < n; ++i) sum += a[i][i];
        return {productResult(sum, exact)};
    }
    if (key == "rank") return {{QString::number(numericalRank(a)), {}}};
    if (key == "rref") {
        rowReduce(a);
        b = std::move(a);
    } else if (key == "lsq") {
        b = leastSquares(a, b);
    } else {
        if (key == "inv" || key == "cond")
            for (int i = 0; i < n; ++i) b[i][i] = 1;
        const mpq_class norm = key == "cond" ? columnNorm(a) : 0;
        const auto det = eliminate(a, b);
        if (key == "det") return {productResult(det, exact)};
        if (det == 0) return {};
        if (key == "cond") return {productResult(norm * columnNorm(b), exact)};
    }
    QList<Fraction> result;
    for (const auto &row : b)
        for (const auto &value : row) result.append(productResult(value, exact));
    return result;
}

namespace {
using Factor = QList<Decimal::Fraction>;

// Complete the orthonormal columns with projected coordinate axes. A
// second pass removes cancellation error from nearly dependent projections.
void completeBasis(Numbers &u, size_t m, size_t count) {
    Number dot;
    for (size_t axis = 0; axis < m && count < m; ++axis) {
        auto col = &u[count * m];
        for (size_t i = 0; i < m; ++i) mpfr_set_ui(col[i].v, i == axis, nearest);
        for (int pass = 0; pass < 2; ++pass) {
            for (size_t j = 0; j < count; ++j) {
                auto prev = &u[j * m];
                mpfr_set_zero(dot.v, 1);
                for (size_t i = 0; i < m; ++i)
                    mpfr_fma(dot.v, prev[i].v, col[i].v, dot.v, nearest);
                mpfr_neg(dot.v, dot.v, nearest);
                for (size_t i = 0; i < m; ++i)
                    mpfr_fma(col[i].v, dot.v, prev[i].v, col[i].v, nearest);
            }
        }
        mpfr_set_zero(dot.v, 1);
        for (size_t i = 0; i < m; ++i)
            mpfr_fma(dot.v, col[i].v, col[i].v, dot.v, nearest);
        if (mpfr_cmp_ui_2exp(dot.v, 1, -400) < 0) continue;
        mpfr_sqrt(dot.v, dot.v, nearest);
        for (size_t i = 0; i < m; ++i) mpfr_div(col[i].v, col[i].v, dot.v, nearest);
        ++count;
    }
}

QList<Factor> singularFactors(const Matrix &a, bool full) {
    const bool wide = a.size() < a.front().size();
    const size_t m = std::max(a.size(), a.front().size());
    const size_t n = std::min(a.size(), a.front().size());
    Numbers columns(m * n), right(n * n);
    const auto values = singularValues(a, columns, right);
    std::vector<size_t> order(n);
    std::iota(order.begin(), order.end(), size_t{0});
    std::stable_sort(order.begin(), order.end(), [&](size_t i, size_t j) {
        return mpfr_greater_p(values[i].v, values[j].v);
    });
    auto append = [](Factor &factor, const Number &x) {
        const auto result = x.format();
        factor.append({result.value, {}, result.error});
    };
    Factor left, rows, spectrum;
    for (size_t j : order) append(spectrum, values[j]);
    if (!full) return {spectrum};

    Numbers u(m * m);
    size_t count = 0;
    for (size_t j : order) {
        if (mpfr_zero_p(values[j].v)) break;
        for (size_t i = 0; i < m; ++i)
            mpfr_div(u[count * m + i].v, columns[j * m + i].v, values[j].v, nearest);
        ++count;
    }
    completeBasis(u, m, count);
    // The HP stack holds V transposed. For a wide input we factored Aᵀ,
    // so swap the bases and transpose both outputs.
    for (size_t i = 0; i < m; ++i)
        for (size_t j = 0; j < m; ++j) append(left, u[wide ? i * m + j : j * m + i]);
    for (size_t i = 0; i < n; ++i)
        for (size_t j = 0; j < n; ++j) append(rows, right[wide ? order[j] * n + i : order[i] * n + j]);
    return wide ? QList<Factor>{rows, left, spectrum} : QList<Factor>{left, rows, spectrum};
}

// Real Schur decomposition by orthogonal similarities. Use extra guard
// digits for the shifts and for multiple roots. Set precision on the
// operands, never on GMP's process-wide default.
class RealSchur {
    using F = mpf_class;
    using Vector = std::vector<F>;
    using Square = std::vector<Vector>;
    const int n;
    const F zero{0, 2048};
    const F tolerance = F(1, 2048) >> 1664;
    Square h, q, magnitude;

    // G maps (x,y) to (r,0). Apply H <- G H Gᵀ and Q <- Q Gᵀ.
    void rotate(int i, int j, F x, F y) {
        if (y == 0) return;
        const F r = sqrt(x*x + y*y);
        const F c = x/r, s = y/r;
        auto apply = [&](F &a, F &b) {
            const F first = c*a + s*b;
            b = c*b - s*a;
            a = first;
        };
        for (int k = 0; k < n; ++k) apply(h[i][k], h[j][k]);
        for (int k = 0; k < n; ++k) {
            apply(h[k][i], h[k][j]);
            apply(q[k][i], q[k][j]);
        }
    }

    // Implicit Francis double shift. Only the first column of the
    // quadratic polynomial in H is needed to introduce the bulge.
    void sweep(int lo, int hi, int step) {
        const F &a = h[lo][lo], &b = h[lo+1][lo];
        F p = h[hi-1][hi-1], r = h[hi][hi];
        F product = h[hi-1][hi]*h[hi][hi-1];
        // Break cycles such as the cyclic permutation matrix.
        if (step % 16 == 0) {
            p = r + abs(h[hi][hi-1]);
            r = p;
            product = 0;
        }
        F x = (a-p)*(a-r) - product + h[lo][lo+1]*b;
        F y = b*((a-p) + (h[lo+1][lo+1]-r));
        F z = b*h[lo+2][lo+1];
        for (int i = lo; i < hi; ++i) {
            if (i > lo) {
                x = h[i][i-1];
                y = h[i+1][i-1];
                if (i+2 <= hi) z = h[i+2][i-1];
            }
            if (i+2 <= hi) {
                rotate(i+1, i+2, y, z);
                if (z != 0) y = sqrt(y*y + z*z);
            }
            rotate(i, i+1, x, y);
            if (i > lo) {
                h[i+1][i-1] = 0;
                if (i+2 <= hi) h[i+2][i-1] = 0;
            }
        }
    }

    // Split a real pair using its better-scaled eigenvector. A conjugate
    // pair remains an unreduced real 2 by 2 block.
    bool splitPair(int i, bool iterated) {
        const int j = i+1;
        const F d = (h[i][i]-h[j][j])/2;
        const F &b = h[i][j], &c = h[j][i];
        F disc = d*d + b*c;
        const F scale = abs(b) + abs(c) + abs(d);
        if (abs(disc) <= tolerance*d*d ||
            (iterated && abs(disc) <= (scale*scale >> 448))) disc = 0;
        if (disc < 0) return false;
        F root = sqrt(disc);
        if (d < 0) root = -root;
        F x = d + root, y = c;
        if (abs(b) > abs(x) && abs(b) > abs(y)) {
            x = b;
            y = root - d;
        }
        rotate(i, j, x, y);
        h[j][i] = 0;
        if (disc == 0) {
            const F mean = (h[i][i]+h[j][j])/2;
            h[i][i] = h[j][j] = mean;
        }
        return true;
    }

    // Bound roundoff in each entry of Qᵀ A Q by (|Q|ᵀ |A| |Q|)ᵢⱼ.
    // This leaves an isolated small eigenvalue on its own scale.
    void clean() {
        Square bound(n, Vector(n, zero));
        for (int i = 0; i < n; ++i)
            for (int j = 0; j < n; ++j)
                for (int k = 0; k < n; ++k)
                    bound[i][j] += magnitude[i][k]*abs(q[k][j]);
        for (int i = 0; i < n; ++i)
            for (int j = i; j < n; ++j) {
                F scale = zero;
                for (int k = 0; k < n; ++k) scale += abs(q[k][i])*bound[k][j];
                if (abs(h[i][j]) <= tolerance*scale) h[i][j] = 0;
            }
    }

    // Solve (H - λI)x = 0 by back substitution. A conflicting row at
    // a repeated root restarts at the earlier eigenvector (Jordan block).
    Vector eigenvector(int k, const Vector &coupling) const {
        Vector x(n, zero), v(n, zero);
        x[k] = 1;
        const F &lambda = h[k][k];
        for (int i = k-1; i >= 0; --i) {
            F sum = zero, scale = zero;
            for (int j = i+1; j <= k; ++j) {
                const F term = h[i][j]*x[j];
                sum += term;
                scale += coupling[j]*abs(x[j]);
            }
            const F gap = lambda - h[i][i];
            if (abs(gap) > tolerance*abs(lambda)) x[i] = sum/gap;
            else if (abs(sum) > tolerance*scale) {
                std::fill(x.begin(), x.end(), zero);
                x[i] = 1;
            }
        }
        int pivot = 0;
        for (int i = 0; i < n; ++i) {
            for (int j = 0; j <= k; ++j) v[i] += q[i][j]*x[j];
            if (abs(v[i]) > abs(v[pivot])) pivot = i;
        }
        const F divisor = v[pivot];
        for (auto &value : v) value /= divisor;
        return v;
    }

    static void append(Factor &out, const F &f) {
        Number value;
        mpfr_set_f(value.v, f.get_mpf_t(), nearest);
        const auto result = value.format();
        out.append({result.value, {}, result.error});
    }

public:
    explicit RealSchur(const Matrix &a) : n(a.size()), h(n, Vector(n, zero)), q(h), magnitude(h) {
        for (int i = 0; i < n; ++i) {
            q[i][i] = 1;
            for (int j = 0; j < n; ++j) {
                h[i][j] = a[i][j];
                magnitude[i][j] = abs(h[i][j]);
            }
        }
        // Upper Hessenberg reduction.
        for (int j = 0; j < n-2; ++j)
            for (int i = n-1; i > j+1; --i) {
                rotate(i-1, i, h[i-1][j], h[i][j]);
                h[i][j] = 0;
            }
    }

    QList<Factor> factors(const QString &key) {
        const bool schur = key == "schur";
        int hi = n-1, steps = 0, shiftedFrom = n;
        while (hi > 0) {
            int lo = hi;
            while (lo > 0) {
                const F scale = abs(h[lo][lo]) + abs(h[lo-1][lo-1]);
                const F sub = abs(h[lo][lo-1]);
                // Multiple roots converge slowly. Relax the split test only
                // after 64 sweeps, still well beyond stored precision.
                const F limit = scale >> (steps > 64 ? 480 : 1664);
                if (sub == 0 || (steps && sub <= limit && sub*abs(h[lo-1][lo]) <= limit*scale)) {
                    h[lo][lo-1] = 0;
                    break;
                }
                --lo;
            }
            if (hi-lo >= 2) {
                if (++steps > 512) return {{Decimal::Fraction{{}, {}, Error::Undefined}}};
                shiftedFrom = lo;
                sweep(lo, hi, steps);
            } else {
                if (lo != hi && !splitPair(lo, lo >= shiftedFrom) && !schur) return {};
                hi = lo-1;
                steps = 0;
            }
        }
        clean();
        Factor first, second;
        if (schur) {
            for (int i = 0; i < n; ++i)
                for (int j = 0; j < n; ++j) {
                    append(first, q[i][j]);
                    append(second, h[i][j]);
                }
            return {first, second};
        }
        for (int i = 0; i < n; ++i) append(second, h[i][i]);
        if (key == "egvl") return {second};
        // At repeated roots a single off-diagonal element may consist
        // entirely of roundoff. Compare with the other couplings in its
        // column before declaring the eigenvector equation inconsistent.
        Vector coupling(n, zero);
        for (int j = 1; j < n; ++j)
            for (int i = 0; i < j; ++i) coupling[j] += abs(h[i][j]);
        Square columns;
        for (int i = 0; i < n; ++i) columns.push_back(eigenvector(i, coupling));
        for (int i = 0; i < n; ++i)
            for (int j = 0; j < n; ++j) append(first, columns[j][i]);
        return {first, second};
    }
};

// Pack Crout factors into A. The diagonal belongs to L, so U has unit
// diagonal. Swap the entire row, including previously computed L entries.
bool crout(Matrix &a, std::vector<int> &order) {
    const auto n = a.size();
    for (size_t k = 0; k < n; ++k) {
        size_t pivot = k;
        for (size_t i = k + 1; i < n; ++i)
            if (abs(a[i][k]) > abs(a[pivot][k])) pivot = i;
        if (a[pivot][k] == 0) {
            // A zero residual row is representable even with a zero pivot.
            // A nonzero row cannot be divided by zero to form unit U.
            while (pivot < n && std::any_of(a[pivot].begin() + k, a[pivot].end(),
                                           [](const mpq_class &x) { return x != 0; })) ++pivot;
            if (pivot == n) return false;
        }
        a[k].swap(a[pivot]);
        std::swap(order[k], order[pivot]);
        if (a[k][k] == 0) continue;
        for (size_t j = k + 1; j < n; ++j) a[k][j] /= a[k][k];
        for (size_t i = k + 1; i < n; ++i)
            for (size_t j = k + 1; j < n; ++j) a[i][j] -= a[i][k] * a[k][j];
    }
    return true;
}

// Store columns contiguously. Factor Aᵀ for LQ and transpose the outputs.
// Apply the same reflectors to I to obtain the full Qᵀ, including the
// orthogonal complement for tall or rank-deficient inputs.
void orthogonalFactors(const Matrix &a, bool lq, std::vector<int> &order, Factor &q, Factor &r) {
    const size_t m = lq ? a.front().size() : a.size();
    const size_t n = order.size();
    std::vector<Number> cols((n + m) * m), v(m), norms(n);
    auto at = [&](size_t i, size_t j) { return cols[j * m + i].v; };
    for (size_t j = 0; j < n + m; ++j)
        for (size_t i = 0; i < m; ++i) {
            if (j >= n) mpfr_set_ui(at(i, j), i == j - n, nearest);
            else mpfr_set_q(at(i, j), (lq ? a[j][i] : a[i][j]).get_mpq_t(), nearest);
        }

    Number alpha, projection, scale, tmp;
    for (size_t k = 0; k < std::min(m, n); ++k) {
        size_t pivot = k;
        for (size_t j = k; j < n; ++j) {
            mpfr_set_zero(norms[j].v, 1);
            for (size_t i = k; i < m; ++i)
                mpfr_fma(norms[j].v, at(i, j), at(i, j), norms[j].v, nearest);
            if (mpfr_greater_p(norms[j].v, norms[pivot].v)) pivot = j;
        }
        if (mpfr_zero_p(norms[pivot].v)) break;
        for (size_t i = 0; i < m; ++i) mpfr_swap(at(i, k), at(i, pivot));
        std::swap(order[k], order[pivot]);

        // H = I − 2vvᵀ/(vᵀv). Choose the sign opposite the leading
        // component so the subtraction forming v cannot cancel.
        mpfr_sqrt(alpha.v, norms[pivot].v, nearest);
        if (mpfr_sgn(at(k, k)) >= 0) mpfr_neg(alpha.v, alpha.v, nearest);
        mpfr_sub(v[k].v, at(k, k), alpha.v, nearest);
        mpfr_set(at(k, k), alpha.v, nearest);
        for (size_t i = k + 1; i < m; ++i) {
            mpfr_set(v[i].v, at(i, k), nearest);
            mpfr_set_zero(at(i, k), 1);
        }
        mpfr_mul(scale.v, alpha.v, v[k].v, nearest);
        mpfr_ui_div(scale.v, 1, scale.v, nearest);
        for (size_t j = k + 1; j < n + m; ++j) {
            mpfr_set_zero(projection.v, 1);
            for (size_t i = k; i < m; ++i)
                mpfr_fma(projection.v, v[i].v, at(i, j), projection.v, nearest);
            mpfr_mul(projection.v, projection.v, scale.v, nearest);
            for (size_t i = k; i < m; ++i) {
                mpfr_mul(tmp.v, v[i].v, projection.v, nearest);
                mpfr_fma(at(i, j), v[i].v, projection.v, at(i, j), nearest);
                // Suppress cancellation noise relative to the update, never
                // relative to an unrelated large column.
                mpfr_div_2ui(tmp.v, tmp.v, 448, nearest);
                if (mpfr_cmpabs(at(i, j), tmp.v) < 0) mpfr_set_zero(at(i, j), 1);
            }
        }
    }
    auto append = [&](Factor &out, size_t i, size_t j) {
        const auto value = cols[j * m + i].format();
        out.append({value.value, {}, value.error});
    };
    for (size_t i = 0; i < m; ++i)
        for (size_t j = 0; j < m; ++j) append(q, lq ? i : j, n + (lq ? j : i));
    for (size_t i = 0; i < (lq ? n : m); ++i)
        for (size_t j = 0; j < (lq ? m : n); ++j) append(r, lq ? j : i, lq ? i : j);
}
}

namespace {
// MPC temporaries never pass through the 64-digit stack representation.
// Norms and rotation coefficients use the same precision as the factors.
struct Z {
    mpc_t z;
    Z(long value = 0) noexcept {
        mpc_init2(z, 512);
        mpc_set_si(z, value, MPC_RNDNN);
    }
    Z(const Z &other) noexcept : Z() { mpc_set(z, other.z, MPC_RNDNN); }
    Z &operator=(const Z &other) noexcept {
        mpc_set(z, other.z, MPC_RNDNN);
        return *this;
    }
    ~Z() { mpc_clear(z); }
    bool zero() const { return mpc_cmp_si(z, 0) == 0; }
    Z conj() const noexcept { Z r; mpc_conj(r.z, z, MPC_RNDNN); return r; }
    Z root() const { Z r; mpc_sqrt(r.z, z, MPC_RNDNN); return r; }
    Z norm() const { Z r; mpc_norm(mpc_realref(r.z), z, nearest); return r; }
    bool negative() const { return mpfr_sgn(mpc_realref(z)) < 0; }
    bool smaller(const Z &b) const { return mpc_cmp_abs(z, b.z) < 0; }
    bool negligible(const Z &scale) const {
        Z limit;
        mpc_div_2ui(limit.z, scale.z, 410, MPC_RNDNN);
        return zero() || smaller(limit);
    }
    Z operator+(const Z &b) const { Z r; mpc_add(r.z, z, b.z, MPC_RNDNN); return r; }
    Z operator-(const Z &b) const { Z r; mpc_sub(r.z, z, b.z, MPC_RNDNN); return r; }
    Z operator*(const Z &b) const { Z r; mpc_mul(r.z, z, b.z, MPC_RNDNN); return r; }
    Z operator/(const Z &b) const { Z r; mpc_div(r.z, z, b.z, MPC_RNDNN); return r; }
};

using ZRow = std::vector<Z>;
using ZMatrix = std::vector<ZRow>;
using ZFactor = QList<Decimal::ComplexResult>;

ZMatrix identityZ(int n) {
    ZMatrix a(n, ZRow(n));
    for (int i = 0; i < n; ++i) a[i][i] = 1;
    return a;
}

ZMatrix adjoint(const ZMatrix &a) {
    ZMatrix b(a.front().size(), ZRow(a.size()));
    for (size_t i = 0; i < a.size(); ++i)
        for (size_t j = 0; j < b.size(); ++j) b[j][i] = a[i][j].conj();
    return b;
}

ZFactor publish(const ZMatrix &a, bool real = false) {
    ZFactor result;
    Number x, y;
    for (const auto &row : a) {
        for (const auto &v : row) {
            mpc_real(x.v, v.z, nearest);
            mpc_imag(y.v, v.z, nearest);
            const auto r = x.format(), t = y.format();
            result.append({r.value, real ? QString() : t.value, r.error != Error::None ? r.error : t.error});
        }
    }
    return result;
}

// Right multiplication by [c -conj(s); s conj(c)].
void rotateColumns(ZMatrix &a, int j, int k, const Z &c, const Z &s) {
    for (auto &row : a) {
        const Z x = row[j], y = row[k];
        row[j] = x*c + y*s;
        row[k] = y*c.conj() - x*s.conj();
    }
}

Z colNorm(const ZMatrix &a, int j, int start = 0) {
    Z sum;
    for (int i = start; i < int(a.size()); ++i) sum = sum + a[i][j].norm();
    return sum.root();
}

// Column-pivoted QR. LQ follows by taking adjoints of all three factors.
QList<ZFactor> complexQR(ZMatrix a, bool lq) {
    if (lq) a = adjoint(a);
    const int m = a.size(), n = a.front().size();
    auto q = identityZ(m), p = identityZ(n);
    for (int j = 0; j < qMin(m, n); ++j) {
        int pivot = j;
        for (int k = j+1; k < n; ++k)
            if (colNorm(a, pivot, j).smaller(colNorm(a, k, j))) pivot = k;
        for (auto &row : a) std::swap(row[j], row[pivot]);
        for (auto &row : p) std::swap(row[j], row[pivot]);
        for (int k = j+1; k < m; ++k) {
            if (a[k][j].zero()) continue;
            const Z length = (a[j][j].norm() + a[k][j].norm()).root();
            const Z c = a[j][j]/length, s = a[k][j]/length;
            for (int i = j; i < n; ++i) {
                const Z x = a[j][i], y = a[k][i];
                a[j][i] = c.conj()*x + s.conj()*y;
                a[k][i] = c*y - s*x;
            }
            a[k][j] = 0;
            rotateColumns(q, j, k, c, s);
        }
    }
    if (lq) return {publish(adjoint(a)), publish(adjoint(q)), publish(adjoint(p), true)};
    return {publish(q), publish(a), publish(p, true)};
}

QList<ZFactor> complexLU(ZMatrix a) {
    const int n = a.size();
    auto p = identityZ(n), u = identityZ(n);
    for (int j = 0; j < n; ++j) {
        int pivot = j;
        for (int i = j+1; i < n; ++i)
            if (a[pivot][j].smaller(a[i][j])) pivot = i;
        a[j].swap(a[pivot]);
        p[j].swap(p[pivot]);
        for (int k = j+1; k < n; ++k) {
            if (a[j][k].zero()) continue;
            if (a[j][j].zero()) return {};
            u[j][k] = a[j][k]/a[j][j];
            a[j][k] = 0;
            for (int i = j+1; i < n; ++i) a[i][k] = a[i][k] - a[i][j]*u[j][k];
        }
    }
    return {publish(a), publish(u), publish(p, true)};
}

// One-sided Jacobi works on the shorter dimension. Avoid forming AᴴA,
// whose condition number would be the square of that of A.
QList<ZFactor> complexSVD(ZMatrix a, bool valuesOnly) {
    const bool wide = a.size() < a.front().size();
    if (wide) a = adjoint(a);
    const int m = a.size(), n = a.front().size();
    auto v = identityZ(n);
    for (int sweep = 0; sweep < 100; ++sweep) {
        bool changed = false;
        for (int j = 0; j < n; ++j) {
            for (int k = j+1; k < n; ++k) {
                Z dot;
                for (const auto &row : a) dot = dot + row[j].conj()*row[k];
                const Z x = colNorm(a, j), y = colNorm(a, k);
                if (dot.negligible(x*y)) continue;
                const Z d = (x*x - y*y)/2;
                const Z h = (d*d + dot.norm()).root();
                const Z t = dot.conj()/(d.negative() ? d-h : d+h);
                const Z c = Z(1)/(t.norm()+1).root();
                rotateColumns(a, j, k, c, c*t);
                rotateColumns(v, j, k, c, c*t);
                // A cancellation residual in a dependent pair is not a new
                // direction. Compare each length to its own pre-rotation norm.
                if (colNorm(a, j).negligible(x))
                    for (auto &row : a) row[j] = 0;
                if (colNorm(a, k).negligible(y))
                    for (auto &row : a) row[k] = 0;
                changed = true;
            }
        }
        if (!changed) break;
        if (sweep == 99) return {};
    }
    ZRow sigma(n);
    for (int j = 0; j < n; ++j) {
        sigma[j] = colNorm(a, j);
        for (int k = j+1; k < n; ++k) {
            const Z length = colNorm(a, k);
            if (!sigma[j].smaller(length)) continue;
            sigma[j] = length;
            for (auto &row : a) std::swap(row[j], row[k]);
            for (auto &row : v) std::swap(row[j], row[k]);
        }
    }
    const auto values = publish({sigma}, true);
    if (valuesOnly) return {values};
    for (auto &row : a) row.resize(m);
    int axis = 0;
    for (int j = 0; j < m; ++j) {
        if (j < n && !sigma[j].zero()) {
            for (auto &row : a) row[j] = row[j]/sigma[j];
            continue;
        }
        // Complete the null space by twice projecting coordinate axes.
        while (axis < m) {
            for (int i = 0; i < m; ++i) a[i][j] = i == axis;
            ++axis;
            for (int pass = 0; pass < 2; ++pass) {
                for (int k = 0; k < j; ++k) {
                    Z dot;
                    for (auto &row : a) dot = dot + row[k].conj()*row[j];
                    for (auto &row : a) row[j] = row[j] - row[k]*dot;
                }
            }
            const Z length = colNorm(a, j);
            if (length.negligible(1)) continue;
            for (auto &row : a) row[j] = row[j]/length;
            break;
        }
    }
    if (wide) return {publish(v), publish(adjoint(a)), values};
    return {publish(a), publish(adjoint(v)), values};
}

// Unitary similarity rotations reduce to Hessenberg form and then chase
// each shifted QR bulge. The accumulated Q also maps eigenvectors back.
void similarity(ZMatrix &a, ZMatrix &q, int j, int k, const Z &x, const Z &y) {
    if (y.zero()) return;
    const Z length = (x.norm() + y.norm()).root();
    const Z c = x/length, s = y/length;
    for (size_t i = 0; i < a.size(); ++i) {
        const Z u = a[j][i], v = a[k][i];
        a[j][i] = c.conj()*u + s.conj()*v;
        a[k][i] = c*v - s*u;
    }
    rotateColumns(a, j, k, c, s);
    rotateColumns(q, j, k, c, s);
}

QList<ZFactor> complexSchur(ZMatrix a, const QString &key) {
    const int n = a.size();
    auto q = identityZ(n);
    for (int j = 1; j < n; ++j)
        for (int k = j+1; k < n; ++k) {
            similarity(a, q, j, k, a[j][j-1], a[k][j-1]);
            a[k][j-1] = 0;
        }
    for (int k = n-1; k > 0; --k) {
        for (int iter = 0; !a[k][k-1].zero(); ++iter) {
            int start = k-1;
            while (start && !a[start][start-1].zero()) --start;
            const Z d = (a[k-1][k-1] - a[k][k])/2;
            const Z root = (d*d + a[k-1][k]*a[k][k-1]).root();
            Z shift = (d+root).smaller(d-root) ? d+root : d-root;
            if (iter % 24 == 23) shift = a[k][k-1];
            shift = shift + a[k][k];
            for (int j = start; j < k; ++j) {
                const Z x = j == start ? a[j][j]-shift : a[j][j-1];
                const Z y = j == start ? a[j+1][j] : a[j+1][j-1];
                similarity(a, q, j, j+1, x, y);
                if (j > start) a[j+1][j-1] = 0;
            }
            const Z scale = a[k][k].norm().root() + a[k-1][k-1].norm().root();
            if (a[k][k-1].negligible(scale)) a[k][k-1] = 0;
            if (iter >= 256) return {};
        }
    }
    if (key == "schur") return {publish(q), publish(a)};
    ZRow lambda(n);
    for (int j = 0; j < n; ++j) lambda[j] = a[j][j];
    if (key == "egvl") return {publish({lambda})};
    ZMatrix vectors(n, ZRow(n));
    for (int j = 0; j < n; ++j) {
        ZRow x(n);
        x[j] = 1;
        for (int i = j-1; i >= 0; --i) {
            Z sum;
            for (int k = i+1; k <= j; ++k) sum = sum + a[i][k]*x[k];
            const Z gap = lambda[j]-lambda[i];
            if (!gap.zero()) x[i] = sum/gap;
            else if (!sum.zero()) {
                x.assign(n, Z());
                x[i] = 1;
            }
        }
        Z pivot;
        for (int i = 0; i < n; ++i) {
            auto &v = vectors[i][j];
            for (int k = 0; k <= j; ++k) v = v + q[i][k]*x[k];
            if (pivot.smaller(v)) pivot = v;
        }
        for (auto &row : vectors) row[j] = row[j]/pivot;
    }
    return {publish(vectors), publish({lambda})};
}
}

QList<QList<Decimal::ComplexResult>> Decimal::complexFactor(const QString &key,
                                                            const QStringList &cells, int n) {
    ZMatrix a(cells.size()/(2*n), ZRow(n));
    for (int i = 0; i < cells.size()/2; ++i)
        mpc_set_q_q(a[i/n][i%n].z, coefficient(cells[2*i]).get_mpq_t(),
                    coefficient(cells[2*i+1]).get_mpq_t(), MPC_RNDNN);
    if (key == "lu") return complexLU(std::move(a));
    if (key == "qr" || key == "lq") return complexQR(std::move(a), key == "lq");
    if (key == "svl" || key == "svd") return complexSVD(std::move(a), key == "svl");
    return complexSchur(std::move(a), key);
}

QList<QList<Decimal::Fraction>> Decimal::factor(const QString &key, const QStringList &cells, int n) {
    const int m = cells.size() / n;
    const int size = key == "qr" ? n : m;
    std::vector<int> order(size);
    std::iota(order.begin(), order.end(), 0);
    Matrix a(m, Row(n));
    bool exact = false;
    for (int i = 0; i < cells.size(); ++i) {
        exact |= cells[i].contains('/');
        a[i / n][i % n] = coefficient(cells[i]);
    }
    if (key == "schur" || key == "egv" || key == "egvl") return RealSchur(a).factors(key);
    if (key == "svl" || key == "svd") return singularFactors(a, key == "svd");
    Factor first, second, permutation;
    if (key == "lu") {
        if (!crout(a, order)) return {};
        for (int i = 0; i < m; ++i)
            for (int j = 0; j < n; ++j) {
                first.append(productResult(i >= j ? a[i][j] : 0, exact));
                second.append(productResult(i < j ? a[i][j] : int(i == j), exact));
            }
    } else if (key == "qr") {
        orthogonalFactors(a, false, order, first, second);
    } else {
        orthogonalFactors(a, true, order, second, first);
    }
    // LU and LQ permute rows (PA). QR permutes columns (AP).
    for (int i = 0; i < size; ++i)
        for (int j = 0; j < size; ++j) {
            const bool one = key == "qr" ? order[j] == i : order[i] == j;
            permutation.append(Fraction{one ? "1" : "0", {}});
        }
    return {first, second, permutation};
}

Decimal::Result Decimal::vectorNorm(const QStringList &values) {
    mpq_class sum;
    for (const auto &value : values) {
        const auto a = coefficient(value);
        sum += a * a;
    }
    // Take the root before applying the stored exponent limits.
    Number result;
    mpfr_set_q(result.v, sum.get_mpq_t(), nearest);
    mpfr_sqrt(result.v, result.v, nearest);
    return result.format();
}

Decimal::Fraction Decimal::determinant2(const QString &a, const QString &b, const QString &c, const QString &d) {
    return productResult(coefficient(a) * coefficient(d) - coefficient(b) * coefficient(c),
                         a.contains('/') || b.contains('/') || c.contains('/') || d.contains('/'));
}

namespace {
// Retain the entire binary logarithm as a rational during centering and
// prediction. The extra guard bits cover closely spaced decimal inputs.
bool logCoordinate(mpq_class &value) {
    if (value <= 0) return false;
    Number number;
    mpfr_set_prec(number.v, 1024);
    if (value > mpq_class(1, 2) && value < 2) {
        value -= 1;
        mpfr_set_q(number.v, value.get_mpq_t(), nearest);
        mpfr_log1p(number.v, number.v, nearest);
    } else {
        mpfr_set_q(number.v, value.get_mpq_t(), nearest);
        mpfr_log(number.v, number.v, nearest);
    }
    mpfr_get_q(value.get_mpq_t(), number.v);
    return true;
}

struct FitMoments {
    bool logX, logY;
    mpq_class sx, sy, xx, yy, xy;

    explicit FitMoments(const QString &model)
        : logX(model == "logfit" || model == "pwrfit"),
          logY(model == "expfit" || model == "pwrfit") {}

    // Independently rounded logs need not satisfy identities such as
    // ln(8) = 3 ln(2) exactly. Only clear cancellation at the scale of
    // the two operands, never small standalone values or exact linear data.
    mpq_class difference(const mpq_class &a, const mpq_class &b) const {
        const mpq_class delta = a - b;
        if ((logX || logY) && (abs(delta) << 900) < abs(a)) return 0;
        return delta;
    }

    bool calculate(const QStringList &x, const QStringList &y) {
        Q_ASSERT(x.size() == y.size() && x.size() >= 2);
        const long n = x.size();
        for (int i = 0; i < n; ++i) {
            auto a = coefficient(x[i]);
            auto b = coefficient(y[i]);
            if ((logX && !logCoordinate(a)) || (logY && !logCoordinate(b))) return false;
            sx += a;
            sy += b;
            xx += a * a;
            yy += b * b;
            xy += a * b;
        }
        xx -= sx * sx / n;
        yy -= sy * sy / n;
        xy = difference(xy, sx * sy / n);
        return true;
    }

    mpq_class squaredCorrelation() const { return xy * xy / (xx * yy); }
};

Result fitValue(const mpq_class &value, bool exponential = false) {
    Number number;
    mpfr_set_q(number.v, value.get_mpq_t(), nearest);
    if (!exponential) return number.format(decimalRounding(number.v, [&] { return value; }));
    mpfr_exp(number.v, number.v, nearest);
    if (mpfr_inf_p(number.v)) return {{}, Error::Overflow};
    if (mpfr_zero_p(number.v)) return {{}, Error::Underflow};
    return number.format();
}
}

QString Decimal::bestFit(const QStringList &x, const QStringList &y, const QStringList &models) {
    // Rank by |r| without taking square roots. Compare at working precision
    // so guard-bit noise from logarithms cannot break a perfect-fit tie.
    QString best;
    Number score, highest;
    for (const auto &model : models) {
        FitMoments fit(model);
        if (!fit.calculate(x, y) || fit.xx == 0) continue;
        if (fit.yy == 0) return "linfit";
        const auto squared = fit.squaredCorrelation();
        mpfr_set_q(score.v, squared.get_mpq_t(), nearest);
        if (best.isEmpty() || mpfr_greater_p(score.v, highest.v)) {
            best = model;
            mpfr_set(highest.v, score.v, nearest);
        }
    }
    return best;
}

QList<Decimal::Result> Decimal::pairedStatistics(const QString &key, const QStringList &x,
                                                const QStringList &y, const QString &model,
                                                const QString &input) {
    FitMoments fit(model);
    if (!fit.calculate(x, y)) return {Result{{}, Error::LogArgument}};
    const long n = x.size();
    if (key == "cov") return {fitValue(fit.xy / (n - 1))};
    if (key == "corr") {
        if (fit.xx == 0 || fit.yy == 0) return {Result{{}, Error::Undefined}};
        Number result;
        const auto squared = fit.squaredCorrelation();
        mpfr_set_q(result.v, squared.get_mpq_t(), nearest);
        mpfr_sqrt(result.v, result.v, nearest);
        if (fit.xy < 0) mpfr_neg(result.v, result.v, nearest);
        return {result.format()};
    }
    if (fit.xx == 0) return {Result{{}, Error::SingularFit}};
    const mpq_class slope = fit.xy / fit.xx;
    const mpq_class intercept = fit.difference(fit.sy, slope * fit.sx) / n;
    if (key == "lr") return {fitValue(intercept, fit.logY), fitValue(slope)};
    auto value = coefficient(input);
    const bool forward = key == "predy";
    if ((forward ? fit.logX : fit.logY) && !logCoordinate(value))
        return {Result{{}, Error::LogArgument}};
    if (forward) return {fitValue(fit.difference(intercept, -slope * value), fit.logY)};
    if (slope == 0) return {Result{{}, Error::DivisionByZero}};
    return {fitValue(fit.difference(value, intercept) / slope, fit.logX)};
}

// The backend checks the dataset and sample size before calling. Accumulate
// exactly so subtracting two large, nearly equal terms cannot erase the variance.
Decimal::Result Decimal::statistic(const QString &key, const QStringList &values) {
    if (key == "median") {
        std::vector<mpq_class> sorted;
        sorted.reserve(values.size());
        for (const auto &value : values) sorted.push_back(coefficient(value));
        std::sort(sorted.begin(), sorted.end());
        const auto mid = sorted.size() / 2;
        mpq_class median = sorted[mid];
        if (sorted.size() % 2 == 0) median = (sorted[mid - 1] + median) / 2;
        Number number;
        mpfr_set_q(number.v, median.get_mpq_t(), nearest);
        return number.format(decimalRounding(number.v, [&] { return median; }));
    }
    const bool extreme = key == "minsig" || key == "maxsig";
    const bool spread = !extreme && key != "mean" && key != "tot";
    mpq_class sum, squares, result;
    for (qsizetype i = 0; i < values.size(); ++i) {
        const auto x = coefficient(values[i]);
        if (extreme) {
            if (!i || (key == "minsig" ? x < result : x > result)) result = x;
        } else {
            sum += x;
            if (spread) squares += x * x;
        }
    }
    const long n = values.size();
    if (key == "tot") result = sum;
    if (key == "mean") result = sum / n;
    if (spread) {
        const bool sample = key == "sdev" || key == "var";
        result = (squares - sum * sum / n) / (sample ? n - 1 : n);
    }
    Number number;
    mpfr_set_q(number.v, result.get_mpq_t(), nearest);
    if (key == "sdev" || key == "psdev") mpfr_sqrt(number.v, number.v, nearest);
    return number.format();
}

namespace {
// SI exponents in kg, m, s, A, K, mol, cd and rad. Keep plane angles distinct
// from scalars so an angle cannot be accidentally added to an ordinary number.
using Dimensions = std::array<int, 8>;
struct Unit {
    Dimensions dimensions{};
    mpq_class scale = 1;
    mpq_class offset = 0; // SI value = (reading + offset) * scale
};

const QMap<QString, Unit> &unitTable() {
    // International inch and pound, standard gravity, US liquid measures.
    // NIST SP 811 Appendix B.9. Derive related factors without rounding.
    static const auto table = [] {
        const mpq_class inch(127, 5000), foot = 12 * inch, pound(45359237, 100000000);
        const mpq_class gallon = 231 * inch * inch * inch, lbf = pound * mpq_class(196133, 20000);
        const mpq_class pi = coefficient(Decimal::pi());
        const Dimensions length{0,1}, area{0,2}, volume{0,3}, mass{1}, time{0,0,1},
            speed{0,1,-1}, temp{0,0,0,0,1}, angle{0,0,0,0,0,0,0,1},
            force{1,1,-2}, pressure{1,-1,-2}, energy{1,2,-2}, power{1,2,-3},
            frequency{0,0,-1}, current{0,0,0,1}, voltage{1,2,-3,-1},
            resistance{1,2,-3,-2}, capacitance{-1,-2,4,2};
        QMap<QString, Unit> units;
        units.insert("nm", {length,mpq_class(1,1000000000)});
        units.insert("um", {length,mpq_class(1,1000000)});
        units.insert("mm", {length,mpq_class(1,1000)});
        units.insert("cm", {length,mpq_class(1,100)});
        units.insert("m", {length});
        units.insert("km", {length,1000});
        units.insert("in", {length,inch});
        units.insert("ft", {length,foot});
        units.insert("yd", {length,3*foot});
        units.insert("mi", {length,5280*foot});
        units.insert("nmi", {length,1852});
        units.insert("ha", {area,10000});
        units.insert("acre", {area,43560*foot*foot});
        units.insert("mL", {volume,mpq_class(1,1000000)});
        units.insert("L", {volume,mpq_class(1,1000)});
        units.insert("tsp", {volume,gallon/768});
        units.insert("tbsp", {volume,gallon/256});
        units.insert("floz", {volume,gallon/128});
        units.insert("cup", {volume,gallon/16});
        units.insert("pt", {volume,gallon/8});
        units.insert("qt", {volume,gallon/4});
        units.insert("gal", {volume,gallon});
        units.insert("galUK", {volume,mpq_class(454609,100000000)});
        units.insert("ug", {mass,mpq_class(1,1000000000)});
        units.insert("mg", {mass,mpq_class(1,1000000)});
        units.insert("g", {mass,mpq_class(1,1000)});
        units.insert("kg", {mass});
        units.insert("t", {mass,1000});
        units.insert("oz", {mass,pound/16});
        units.insert("lb", {mass,pound});
        units.insert("st", {mass,14*pound});
        units.insert("ns", {time,mpq_class(1,1000000000)});
        units.insert("us", {time,mpq_class(1,1000000)});
        units.insert("ms", {time,mpq_class(1,1000)});
        units.insert("s", {time});
        units.insert("min", {time,60});
        units.insert("hr", {time,3600});
        units.insert("d", {time,86400});
        units.insert("wk", {time,604800});
        units.insert("mph", {speed,5280*foot/3600});
        units.insert("knot", {speed,mpq_class(463,900)});
        units.insert("K", {temp});
        units.insert("degC", {temp,1,mpq_class(5463,20)});
        units.insert("degF", {temp,mpq_class(5,9),mpq_class(45967,100)});
        units.insert("degR", {temp,mpq_class(5,9)});
        units.insert("rad", {angle});
        units.insert("deg", {angle,pi/180});
        units.insert("grad", {angle,pi/200});
        units.insert("arcmin", {angle,pi/10800});
        units.insert("arcsec", {angle,pi/648000});
        units.insert("N", {force});
        units.insert("kN", {force,1000});
        units.insert("lbf", {force,lbf});
        units.insert("Pa", {pressure});
        units.insert("kPa", {pressure,1000});
        units.insert("MPa", {pressure,1000000});
        units.insert("bar", {pressure,100000});
        units.insert("atm", {pressure,101325});
        units.insert("psi", {pressure,lbf/(inch*inch)});
        units.insert("torr", {pressure,mpq_class(20265,152)});
        units.insert("J", {energy});
        units.insert("kJ", {energy,1000});
        units.insert("cal", {energy,mpq_class(523,125)});
        units.insert("kcal", {energy,4184});
        units.insert("Wh", {energy,3600});
        units.insert("kWh", {energy,3600000});
        units.insert("W", {power});
        units.insert("kW", {power,1000});
        units.insert("MW", {power,1000000});
        units.insert("hp", {power,550*foot*lbf});
        units.insert("Hz", {frequency});
        units.insert("kHz", {frequency,1000});
        units.insert("MHz", {frequency,1000000});
        units.insert("GHz", {frequency,1000000000});
        units.insert("A", {current});
        units.insert("mA", {current,mpq_class(1,1000)});
        units.insert("V", {voltage});
        units.insert("mV", {voltage,mpq_class(1,1000)});
        units.insert("kV", {voltage,1000});
        units.insert("ohm", {resistance});
        units.insert("kohm", {resistance,1000});
        units.insert("F", {capacitance});
        units.insert("uF", {capacitance,mpq_class(1,1000000)});
        units.insert("C", {{0,0,1,1}});
        units.insert("H", {{1,2,-2,-2}});
        units.insert("mol", {{0,0,0,0,0,1}});
        units.insert("cd", {{0,0,0,0,0,0,1}});
        return units;
    }();
    return table;
}

using Powers = QMap<QString, int>;

bool parseUnit(const QString &text, Unit &unit, Powers &powers) {
    if (text.isEmpty()) return true; // ordinary scalar
    if (text.size() > 128) return false;
    static const QRegularExpression term(R"(([A-Za-z]+)(?:\^(-?[0-9]{1,2}))?)");
    int pos = text.startsWith("1/") ? 1 : 0;
    while (pos < text.size()) {
        int sign = 1;
        if (pos) {
            const auto op = text[pos++];
            if (op != '*' && op != '/') return false;
            if (op == '/') sign = -1;
        }
        const auto m = term.match(text, pos, QRegularExpression::NormalMatch,
                                  QRegularExpression::AnchorAtOffsetMatchOption);
        if (!m.hasMatch()) return false;
        const auto symbol = m.captured(1);
        const auto it = unitTable().constFind(symbol);
        if (it == unitTable().cend()) return false;
        const int exponent = sign * (m.hasCaptured(2) ? m.captured(2).toInt() : 1);
        if (!exponent || std::abs(exponent) > 12) return false;
        if (it->offset != 0) {
            if (text != symbol) return false;
            unit.offset = it->offset;
        }
        powers[symbol] += exponent;
        for (size_t i = 0; i < unit.dimensions.size(); ++i)
            unit.dimensions[i] += exponent * it->dimensions[i];
        for (int j = 0; j < std::abs(exponent); ++j) {
            if (exponent > 0) unit.scale *= it->scale;
            else unit.scale /= it->scale;
        }
        pos = m.capturedEnd();
    }
    return true;
}

QString unitText(const Powers &terms) {
    QStringList numerator, denominator;
    for (auto it = terms.cbegin(); it != terms.cend(); ++it) {
        const int n = std::abs(it.value());
        if (n) (it.value() > 0 ? numerator : denominator)
            << it.key() + (n == 1 ? QString() : "^" + QString::number(n));
    }
    if (denominator.isEmpty()) return numerator.join('*');
    return (numerator.isEmpty() ? QString("1") : numerator.join('*')) + "/" + denominator.join('/');
}

QString siName(const Dimensions &dimensions) {
    static const QStringList symbols{"kg","m","s","A","K","mol","cd","rad"};
    Powers terms;
    for (size_t i = 0; i < dimensions.size(); ++i) terms[symbols[i]] = dimensions[i];
    return unitText(terms);
}
}

const QStringList &Decimal::unitSymbols() {
    static const QStringList symbols = unitTable().keys() + QStringList{
        "mm^2", "cm^2", "m^2", "km^2", "in^2", "ft^2", "yd^2", "mi^2",
        "cm^3", "m^3", "in^3", "ft^3", "m/s", "km/hr", "ft/s"
    };
    return symbols;
}

bool Decimal::validUnit(const QString &unit) {
    Unit ignored;
    Powers terms;
    return parseUnit(unit, ignored, terms);
}

Decimal::Quantity Decimal::quantity(const QString &key, const QString &x, const QString &xu,
                                    const QString &y, const QString &yu) {
    Unit a, b;
    Powers ax, by;
    const Quantity incompatible{{{}, Error::IncompatibleUnits}, {}};
    // Only validated unit strings from the backend reach arithmetic.
    parseUnit(xu, a, ax);
    parseUnit(yu, b, by);
    const mpq_class xv = coefficient(x), yv = coefficient(y);
    mpq_class result;
    QString unit;
    if (key == "convert" || key == "+" || key == "-") {
        if (a.dimensions != b.dimensions || xu.isEmpty() || yu.isEmpty()) return incompatible;
        if (key != "convert" && a.offset != b.offset) return incompatible;
        result = (yv + b.offset) * b.scale / a.scale - a.offset;
        if (key == "+") result += xv;
        if (key == "-") result -= xv;
        unit = xu;
    } else if (key == "ubase") {
        if (xu.isEmpty()) return incompatible;
        result = (xv + a.offset) * a.scale;
        unit = siName(a.dimensions);
    } else if (key == "neg") {
        result = -xv;
        unit = xu;
    } else if (key == "*" || key == "/" || key == "square" || key == "inv") {
        if (a.offset != 0 || b.offset != 0) return incompatible;
        if ((key == "/" || key == "inv") && xv == 0) return {{{}, Error::DivisionByZero}, {}};
        if (key == "square") { by = ax; result = xv * xv; }
        if (key == "inv") result = 1 / xv;
        if (key == "*") result = yv * xv;
        if (key == "/") result = yv / xv;
        const int direction = key == "/" || key == "inv" ? -1 : 1;
        for (auto it = ax.cbegin(); it != ax.cend(); ++it) by[it.key()] += direction * it.value();
        unit = unitText(by);
        if (key == "/" && a.dimensions == b.dimensions) {
            result *= b.scale / a.scale;
            unit.clear();
        }
    } else return incompatible;
    if (!validUnit(unit)) return {{{}, Error::InvalidUnit}, {}};
    Number value;
    mpfr_set_q(value.v, result.get_mpq_t(), nearest);
    return {value.format(), unit};
}

// Regularized incomplete beta I_x(a,b). Keep x and 1-x separately so
// a tiny tail survives even when its complement rounds to one.
static void betaTail(mpfr_ptr out, mpfr_ptr x, mpfr_ptr y, int twiceA, int twiceB) {
    using F = mpf_class;
    F z(0, 512), a(twiceA, 512), b(twiceB, 512);
    a /= 2;
    b /= 2;
    mpfr_get_f(z.get_mpf_t(), x, nearest);
    const bool complement = z * (a + b + 2) > a + 1;
    if (complement) {
        std::swap(x, y);
        std::swap(a, b);
        mpfr_get_f(z.get_mpf_t(), x, nearest);
    }

    // DLMF 8.17.22. Track successive numerator/denominator convergents
    // instead of dividing by potentially zero intermediate terms.
    F p(1, 512), q(1, 512), prevP(0, 512), prevQ(1, 512);
    const F tolerance = F(1, 512) >> 320;
    for (long i = 1; ; ++i) {
        const long m = i / 2;
        F d(0, 512);
        if (i % 2) d = -(a+m)*(a+b+m)*z / ((a+i-1)*(a+i));
        else d = m*(b-m)*z / ((a+i-1)*(a+i));
        prevP = p + d*prevP;
        prevQ = q + d*prevQ;
        p.swap(prevP);
        q.swap(prevQ);
        if (abs(p*prevQ - prevP*q) <= tolerance*abs(p*prevQ)) break;
    }
    Number alpha, beta, norm;
    mpfr_set_f(alpha.v, a.get_mpf_t(), nearest);
    mpfr_set_f(beta.v, b.get_mpf_t(), nearest);
    mpfr_beta(norm.v, alpha.v, beta.v, nearest);
    mpfr_pow(x, x, alpha.v, nearest);
    mpfr_pow(y, y, beta.v, nearest);
    p /= q*a;
    mpfr_set_f(out, p.get_mpf_t(), nearest);
    mpfr_mul(out, out, x, nearest);
    mpfr_mul(out, out, y, nearest);
    mpfr_div(out, out, norm.v, nearest);
    if (complement) mpfr_ui_sub(out, 1, out, nearest);
}

// For even degrees the regularized beta is a finite binomial sum.
// Start at k = N with z^N, then accumulate terms down to k = d/2.
// The ratio (1-z)/z = n*x/d stays rational for stored decimal input.
static mpq_class exactFTail(int n, int d, const QString &x) {
    const int count = (n + d) / 2 - 1;
    const mpq_class ratio = coefficient(x) * n / d;
    const mpq_class z = 1 / (1 + ratio);
    mpq_class term;
    mpz_pow_ui(term.get_num_mpz_t(), z.get_num_mpz_t(), count);
    mpz_pow_ui(term.get_den_mpz_t(), z.get_den_mpz_t(), count);
    mpq_class sum = term;
    for (int k = count; k > d / 2; --k) {
        term *= ratio * k / (count - k + 1);
        sum += term;
    }
    return sum;
}

Decimal::Result Decimal::upperTail(const QString &key, const QStringList &args) {
    Number x(args.last()), out, a, b;
    if (key == "utpn") {
        Number mean(args[0]), variance(args[1]);
        if (mpfr_sgn(variance.v) < 0) return {{}, Error::InvalidNumber};
        if (mpfr_zero_p(variance.v)) return {mpfr_less_p(x.v, mean.v) ? "1" : "0"};
        mpfr_sub(x.v, x.v, mean.v, nearest);
        mpfr_mul_ui(a.v, variance.v, 2, nearest);
        mpfr_sqrt(a.v, a.v, nearest);
        mpfr_div(x.v, x.v, a.v, nearest);
        mpfr_erfc(out.v, x.v, nearest);
        mpfr_div_ui(out.v, out.v, 2, nearest);
    } else {
        constexpr int maxDegrees = 1000000;
        const int n = roundedSize(args[0], maxDegrees);
        const int d = key == "utpf" ? roundedSize(args[1], maxDegrees) : 1;
        if (!n || !d) return {{}, Error::InvalidNumber};
        const bool student = key == "utpt";
        if (!student && mpfr_sgn(x.v) <= 0) return {"1"};
        if (key == "utpc") {
            // Markov applied to exp(X/4) bounds this tail by 2^(n/2) exp(-x/4).
            if (mpfr_cmp_ui(x.v, 2*n + 100000) >= 0) return {{}, Error::Underflow};
            // Q(s+1,z) = Q(s,z) + exp(-z) z^s / Gamma(s+1).
            // Seed at s=1 or 1/2. Every added term is positive.
            mpfr_div_ui(x.v, x.v, 2, nearest);
            mpfr_neg(a.v, x.v, nearest);
            mpfr_exp(a.v, a.v, nearest);
            if (n % 2) {
                mpfr_sqrt(b.v, x.v, nearest);
                mpfr_erfc(out.v, b.v, nearest);
                mpfr_mul(a.v, a.v, b.v, nearest);
                mpfr_const_pi(b.v, nearest);
                mpfr_sqrt(b.v, b.v, nearest);
                mpfr_div(a.v, a.v, b.v, nearest);
            } else {
                mpfr_set(out.v, a.v, nearest);
                mpfr_mul(a.v, a.v, x.v, nearest);
            }
            for (int k = n % 2 ? 1 : 2; k < n; k += 2) {
                mpfr_mul_ui(a.v, a.v, 2, nearest);
                mpfr_div_ui(a.v, a.v, k, nearest);
                mpfr_add(out.v, out.v, a.v, nearest);
                mpfr_mul(a.v, a.v, x.v, nearest);
            }
        } else {
            // t² has the F(1,n) distribution. Reflect negative t at zero.
            if (student) mpfr_sqr(b.v, x.v, nearest);
            else mpfr_mul_ui(b.v, x.v, n, nearest);
            const unsigned long denominator = student ? n : d;
            Number sum;
            mpfr_add_ui(sum.v, b.v, denominator, nearest);
            mpfr_ui_div(a.v, denominator, sum.v, nearest);
            mpfr_div(b.v, b.v, sum.v, nearest);
            betaTail(out.v, a.v, b.v, denominator, student ? 1 : n);
            // Bound exact work for large degrees and extreme exponents.
            // Only a possible decimal midpoint needs the rational sum.
            if (n % 2 == 0 && d % 2 == 0 && n + d <= 1024 && std::abs(mpfr_get_exp(x.v)) <= 256)
                return out.format(decimalRounding(out.v, [&] { return exactFTail(n, d, args.last()); }));
            if (student) {
                mpfr_div_ui(out.v, out.v, 2, nearest);
                if (mpfr_sgn(x.v) < 0) mpfr_ui_sub(out.v, 1, out.v, nearest);
            }
        }
    }
    if (mpfr_zero_p(out.v)) return {{}, Error::Underflow};
    return out.format();
}
