#include "restricted.h"
#include <algorithm>
#include <utility>

const QList<Restricted::Operation> &Restricted::catalog(Profile profile) {
    constexpr auto Real = Type::Real;
    static const Operation add{"+", {Real, Real}, Real, {"7", "2", "+"}, "9"};
    static const Operation subtract{"-", {Real, Real}, Real, {"7", "2", "-"}, "5"};
    static const Operation multiply{"*", {Real, Real}, Real, {"7", "2", "*"}, "14"};
    static const Operation divide{"/", {Real, Real}, Real, {"7", "2", "/"}, "3.5"};
    static const Operation root{"sqrt", {Real}, Real, {"9", "sqrt"}, "3"};

    // Review additions independently for each caller.
    static const QList<Operation> story{add, subtract, multiply, divide, root};
    static const QList<Operation> mcp{add, subtract, multiply, divide, root};
    static const QList<Operation> none;
    switch (profile) {
    case Profile::Story: return story;
    case Profile::MCP: return mcp;
    }
    return none;
}

Restricted::Calculation Restricted::Calculation::evaluate(
        Profile profile, QStringList tokens, const std::function<bool()> &cancelled,
        QDeadlineTimer deadline) {
    deadline = std::min(deadline, QDeadlineTimer(250, Qt::PreciseTimer));
    const auto &operations = catalog(profile);
    if (operations.isEmpty()) return Error::InvalidProfile;
    if (tokens.size() > 128) return Error::TokenLimit;

    // Resolve every token before even parsing the first number with MPFR.
    static const QRegularExpression literal(R"(\A[+-]?[0-9]+(?:\.[0-9]+)?\z)");
    QList<const Operation *> plan;
    int depth = 0;
    for (const auto &token : std::as_const(tokens)) {
        if (token.size() > 66) return Error::InvalidToken;
        const auto op = std::find_if(operations.begin(), operations.end(),
                                     [&](const Operation &item) { return item.token == token; });
        if (op == operations.end()) {
            const int digits = token.size() - token.contains('.') - token.startsWith('+') - token.startsWith('-');
            if (digits > 64 || !literal.match(token).hasMatch()) return Error::InvalidToken;
            plan.append(nullptr);
        } else {
            depth -= op->operands.size();
            if (depth < 0) return Error::Underflow;
            plan.append(&*op);
        }
        if (++depth > 32) return Error::DepthLimit;
    }
    if (depth != 1) return Error::ResultCount;

    Backend isolated;
    auto &stack = isolated.state.stack;
    for (qsizetype i = 0; ; ++i) {
        if (cancelled && cancelled()) return Error::Cancelled;
        if (deadline.hasExpired()) return Error::Timeout;
        if (i == plan.size()) break;
        const auto *op = plan.at(i);
        if (!op) {
            stack.append(Backend::Value::real(Decimal::parse(tokens.at(i)).value));
            continue;
        }
        const auto x = stack.takeLast();
        const auto y = op->operands.size() == 2 ? stack.takeLast() : Backend::Value{};
        const auto result = Decimal::calculate(op->token, x.text, y.text, 0);
        if (result.error != Decimal::Error::None) return {Error::Arithmetic, result.error};
        // Canonical real text uses scientific notation outside the fixed range.
        // Bound the next operation's MPFR precision and rational rounding work.
        const auto marker = result.value.indexOf('e');
        if (marker >= 0 && qAbs(result.value.mid(marker + 1).toInt()) > 256)
            return Error::Magnitude;
        stack.append(Backend::Value::real(result.value));
    }
    Calculation result(Error::None);
    result.value = stack.first();
    result.preview = isolated.rows().first();
    return result;
}

Restricted::Target::Target(Backend &backend) : backend(&backend), revision(backend.revision) {}

Restricted::Acceptance Restricted::Target::accept(const Calculation &calculation) const {
    if (calculation.error() != Error::None || calculation.value.text.isEmpty()) return Acceptance::Invalid;
    if (!backend || revision != backend->revision) return Acceptance::Stale;
    if (backend->editing()) return Acceptance::Editing;
    if (backend->state.stack.size() >= 100) return Acceptance::Full;
    backend->execute({}, {}, {}, 0, nullptr, nullptr, &calculation.value);
    return Acceptance::Accepted;
}
