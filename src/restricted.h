#pragma once

#include <QStringList>

namespace Restricted {
enum class Profile { Story, MCP };
enum class Type { Real };

// Operands are listed in RPN order (y, x for binary operations).
struct Operation {
    QString token;
    QList<Type> operands;
    Type result;
    QStringList example;
    QString expected;
};

const QList<Operation> &catalog(Profile profile);
}
