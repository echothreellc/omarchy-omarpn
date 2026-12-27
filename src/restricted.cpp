#include "restricted.h"
#include <algorithm>
#include <utility>

const QList<Restricted::Operation> &Restricted::functions() {
    constexpr auto R = Type::Real;
    // Examples use degrees. Aliases are search terms, never executable tokens.
    static const QList<Operation> entries{
        {"^", {R,R}, R, {"2","3","^"}, "8", "power", "y raised to x", {"power", "exponent", "compound interest", "raised to", "cubed"}},
        {"square", {R}, R, {"3","square"}, "9", "square", "x times itself", {"sq", "squared", "square"}},
        {"root", {R,R}, R, {"81","4","root"}, "3", "root", "xth root of y", {"nth root", "cube root", "fourth root"}},
        {"ln", {R}, R, {"1","ln"}, "0", "natural-log", "natural logarithm of x", {"natural log", "natural logarithm", "log base e"}},
        {"log", {R}, R, {"100","log"}, "2", "common-log", "base 10 logarithm of x", {"log10", "common log", "base 10 logarithm", "decibels"}},
        {"logx", {R,R}, R, {"8","2","logx"}, "3", "log-base", "logarithm of y in base x", {"log base", "logarithm base", "log2"}},
        {"exp", {R}, R, {"0","exp"}, "1", "exponential", "e raised to x", {"exponential", "continuous growth", "continuously compounded", "exponential decay"}},
        {"ten", {R}, R, {"3","ten"}, "1000", "power-ten", "10 raised to x", {"antilog", "power of ten", "ten raised to"}},
        {"abs", {R}, R, {"-7","abs"}, "7", "absolute", "absolute value of x", {"absolute value", "absolute difference", "magnitude"}},
        {"neg", {R}, R, {"4","neg"}, "-4", "negative", "change sign of x", {"negate", "opposite sign", "additive inverse"}},
        {"inv", {R}, R, {"4","inv"}, "0.25", "reciprocal", "1 divided by x", {"reciprocal", "multiplicative inverse"}},
        {"%", {R,R}, R, {"200","15","%"}, "30", "percent", "x percent of y", {"percent", "percentage", "discount", "sales tax"}, false, true},
        {"fact", {R}, R, {"5","fact"}, "120", "factorial", "factorial of integer x", {"factorial", "permutations", "arrangements"}},
        {"pi", {}, R, {"pi"}, "3.141592654", "pi", "circle constant", {"π", "circle", "circumference", "radius", "diameter"}},
        {"euler", {}, R, {"euler"}, "2.718281828", "euler", "Euler's number", {"euler's number", "natural base"}},
        {"sin", {R}, R, {"0","sin"}, "0", "sine", "sine of x", {"sine", "opposite side"}, true},
        {"cos", {R}, R, {"0","cos"}, "1", "cosine", "cosine of x", {"cosine", "adjacent side"}, true},
        {"tan", {R}, R, {"0","tan"}, "0", "tangent", "tangent of x", {"tangent", "angle of elevation"}, true},
        {"asin", {R}, R, {"0","asin"}, "0", "arcsine", "inverse sine of x", {"arcsin", "inverse sine", "arcsine"}, true},
        {"acos", {R}, R, {"1","acos"}, "0", "arccosine", "inverse cosine of x", {"arccos", "inverse cosine", "arccosine"}, true},
        {"atan", {R}, R, {"0","atan"}, "0", "arctangent", "inverse tangent of x", {"arctan", "inverse tangent", "arctangent"}, true}
    };
    return entries;
}

const QList<Restricted::Operation> &Restricted::catalog(Profile profile) {
    constexpr auto Real = Type::Real;
    static const Operation add{"+", {Real, Real}, Real, {"7", "2", "+"}, "9", "addition", "addition", {"addition"}};
    static const Operation subtract{"-", {Real, Real}, Real, {"7", "2", "-"}, "5", "subtraction", "subtraction", {"subtraction"}};
    static const Operation multiply{"*", {Real, Real}, Real, {"7", "2", "*"}, "14", "multiplication", "multiplication", {"multiplication"}};
    static const Operation divide{"/", {Real, Real}, Real, {"7", "2", "/"}, "3.5", "division", "division", {"division"}};
    static const Operation root{"sqrt", {Real}, Real, {"9", "sqrt"}, "3", "square-root", "square root", {"square root"}};

    // Review additions independently for each caller.
    static const QList<Operation> story{add, subtract, multiply, divide, root};
    static const auto mcp = [] {
        QList<Operation> reviewed{add, subtract, multiply, divide, root};
        const QStringList tokens{"^", "square", "root", "ln", "log", "logx", "exp", "ten", "abs", "neg", "inv", "fact", "pi", "euler", "sin", "cos", "tan", "asin", "acos", "atan"};
        for (const auto &op : functions())
            if (tokens.contains(op.token)) reviewed.append(op);
        constexpr auto R = Type::Real;
        reviewed.append({
            {"sinh",{R},R,{"0","sinh"},"0","sinh","hyperbolic sine",{}},
            {"cosh",{R},R,{"0","cosh"},"1","cosh","hyperbolic cosine",{}},
            {"tanh",{R},R,{"0","tanh"},"0","tanh","hyperbolic tangent",{}},
            {"asinh",{R},R,{"0","asinh"},"0","asinh","inverse hyperbolic sine",{}},
            {"acosh",{R},R,{"1","acosh"},"0","acosh","inverse hyperbolic cosine",{}},
            {"atanh",{R},R,{"0","atanh"},"0","atanh","inverse hyperbolic tangent",{}},
            {"comb",{R,R},R,{"5","2","comb"},"10","comb","combinations of y taken x at a time",{}},
            {"perm",{R,R},R,{"5","2","perm"},"20","perm","ordered permutations of y taken x at a time",{}}
        });
        return reviewed;
    }();
    static const QList<Operation> none;
    switch (profile) {
    case Profile::Story: return story;
    case Profile::MCP: return mcp;
    }
    return none;
}

Restricted::Calculation Restricted::Calculation::evaluate(
        Profile profile, QStringList tokens, const std::function<bool()> &cancelled,
        QDeadlineTimer deadline, const QStringList &advertised, unsigned long turn, bool quantities) {
    const bool mcp = profile == Profile::MCP;
    deadline = std::min(deadline, QDeadlineTimer(mcp ? 2000 : 250, Qt::PreciseTimer));
    auto operations = catalog(profile);
    // The request may narrow this independent allowlist. It cannot add tokens.
    if (profile == Profile::Story && !advertised.isEmpty()) {
        for (const auto &op : functions())
            if (advertised.contains(op.token)) operations << op;
    }
    quantities = quantities && profile == Profile::Story;
    if (quantities && tokens.size() >= 3 && tokens.last() == "convert" &&
        tokens.at(tokens.size()-2).startsWith("1_") && tokens.count("convert") == 1)
        operations << Operation{"convert", {Type::Real, Type::Real}, Type::Real, {}, {}, {}, {}, {}};
    if (operations.isEmpty()) return Error::InvalidProfile;
    if (tokens.size() > (mcp ? 1024 : 128)) return Error::TokenLimit;

    // Resolve every token before even parsing the first number with MPFR.
    static const QRegularExpression literal(R"(\A[+-]?[0-9]+(?:\.[0-9]+)?\z)");
    QList<const Operation *> plan;
    int depth = 0, work = 0;
    for (int i = 0; i < tokens.size(); ++i) {
        const auto &token = tokens.at(i);
        if (token.size() > 66) return Calculation(Error::InvalidToken, token).at(i);
        const auto op = std::find_if(operations.begin(), operations.end(),
                                     [&](const Operation &item) { return item.token == token; });
        if (op == operations.end()) {
            const auto number = token.section('_',0,0);
            if (number != token && (!quantities || token.endsWith('_') ||
                !Decimal::validUnit(token.mid(number.size()+1)))) return Calculation(Error::InvalidToken, token).at(i);
            const int digits = number.size() - number.contains('.') - number.startsWith('+') - number.startsWith('-');
            if (digits > 64 || !literal.match(number).hasMatch()) return Calculation(Error::InvalidToken, token).at(i);
            plan.append(nullptr);
        } else {
            if (depth < op->operands.size()) return Calculation(Error::Underflow, token, depth).at(i);
            depth -= op->operands.size() - int(op->keepsY);
            plan.append(&*op);
        }
        // Charge the whole plan before evaluating even the first operand.
        work += !plan.last() || token == "+" || token == "-" || token == "*" || token == "/" ? 1
              : token == "sqrt" ? 2 : 8;
        if (mcp && work > 4096) return Calculation(Error::WorkLimit).at(i);
        if (++depth > (mcp ? 100 : 32)) return Calculation(Error::DepthLimit).at(i);
    }
    if (depth != 1) return {Error::ResultCount, QString(), depth};

    Backend isolated;
    auto &stack = isolated.state.stack;
    for (qsizetype i = 0; ; ++i) {
        if (cancelled && cancelled()) return Error::Cancelled;
        if (deadline.hasExpired()) return Error::Timeout;
        if (i == plan.size()) break;
        const auto *op = plan.at(i);
        if (!op) {
            stack.append(Backend::Value::real(Decimal::parse(tokens.at(i).section('_',0,0)).value));
            stack.last().unit = tokens.at(i).section('_',1);
            continue;
        }
        const auto &key = op->token;
        if (op->operands.isEmpty()) {
            const auto value = key == "pi" ? Decimal::pi() : Decimal::calculate("exp", "1", "0", 0).value;
            stack.append(Backend::Value::real(value));
            continue;
        }
        auto x = stack.takeLast();
        const auto y = op->operands.size() == 2 ? (op->keepsY ? stack.last() : stack.takeLast()) : Backend::Value{};
        // Bound expensive operations before entering MPFR, including values
        // computed by earlier tokens. Check exact decimals, never display text.
        if (key == "fact" || key == "^" || key == "root" || key == "exp" || key == "ten" ||
            key == "sinh" || key == "cosh") {
            const QString limit = key == "fact" ? "150" : "4096";
            const auto magnitude = x.text.startsWith('-') ? x.text.mid(1) : x.text;
            if (Decimal::compare(">", magnitude, limit) ||
                (key == "root" && magnitude != "0" && Decimal::compare("<", magnitude, "0.0001")))
                return Calculation(Error::Magnitude).at(i);
        }
        auto mode = turn;
        if (!x.unit.isEmpty() && (key == "sin" || key == "cos" || key == "tan")) {
            static const QHash<QString,unsigned long> angles{
                {"rad",0},{"deg",360},{"grad",400},{"arcmin",21600},{"arcsec",1296000}};
            if (!angles.contains(x.unit)) return Calculation(Error::Arithmetic, Decimal::Error::IncompatibleUnits).at(i);
            mode = angles.value(x.unit);
            x.unit.clear();
        }
        Decimal::Result result;
        QString unit;
        if (!x.unit.isEmpty() || !y.unit.isEmpty()) {
            // Offset scales support absolute conversion only.
            static const QStringList temperatures{"degC","degF","K","degR"};
            if (key != "convert" && (temperatures.contains(x.unit) || temperatures.contains(y.unit)))
                return Calculation(Error::Arithmetic, Decimal::Error::IncompatibleUnits).at(i);
            const auto quantity = Decimal::quantity(key, x.text, x.unit, y.text, y.unit);
            result = quantity.number;
            unit = quantity.unit;
        } else {
            result = key == "abs" ? Decimal::magnitude(x.text, "0")
                                  : Decimal::calculate(key, x.text, y.text, mode);
        }
        if (result.error != Decimal::Error::None) return Calculation(Error::Arithmetic, result.error).at(i);
        // Canonical real text uses scientific notation outside the fixed range.
        // Bound the next operation's MPFR precision and rational rounding work.
        const auto marker = result.value.indexOf('e');
        if (marker >= 0 && qAbs(result.value.mid(marker + 1).toInt()) > 256)
            return Calculation(Error::Magnitude).at(i);
        stack.append(Backend::Value::real(result.value));
        stack.last().unit = unit;
    }
    Calculation result(Error::None);
    result.value = stack.first();
    result.preview = isolated.rows().first();
    return result;
}

QString Restricted::Calculation::display(int significantDigits) const {
    if (failure != Error::None || significantDigits < 1 || significantDigits > 64) return {};
    return Decimal::display(value.text, 0, significantDigits, false, false);
}

Restricted::Target::Target(Backend &backend) : backend(&backend), revision(backend.revision) {}

Restricted::Acceptance Restricted::Target::accept(const Calculation &calculation) const {
    if (calculation.error() != Error::None || calculation.value.text.isEmpty()) return Acceptance::Invalid;
    if (!current()) return Acceptance::Stale;
    if (backend->editing()) return Acceptance::Editing;
    if (backend->state.stack.size() >= 100) return Acceptance::Full;
    backend->execute({}, {}, {}, 0, nullptr, nullptr, &calculation.value);
    return Acceptance::Accepted;
}
