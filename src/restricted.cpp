#include "restricted.h"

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
