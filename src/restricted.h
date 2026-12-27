#pragma once

#include <QStringList>
#include "backend.h"
#include "decimal.h"
#include <QDeadlineTimer>
#include <QPointer>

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
    QString id, description;
    QStringList aliases;
    bool angular = false;
    bool keepsY = false;
    QString inputs() const {
        return operands.isEmpty() ? QString() : operands.size() == 1 ? "x " : "y x ";
    }
};

const QList<Operation> &catalog(Profile profile);
// Discovery metadata alone grants no execution permissions.
const QList<Operation> &functions();

enum class Error { None, InvalidProfile, TokenLimit, InvalidToken, DepthLimit, Underflow,
                   ResultCount, Arithmetic, Magnitude, WorkLimit, Cancelled, Timeout };

class Calculation {
public:
    static Calculation evaluate(Profile profile, QStringList tokens,
                                const std::function<bool()> &cancelled = {},
                                QDeadlineTimer deadline = QDeadlineTimer::Forever,
                                const QStringList &advertised = {}, unsigned long turn = 360,
                                bool quantities = false);
    QString errorToken() const { return token; }
    int errorIndex() const { return index; } // -1 for whole-request errors
    int resultCount() const { return count; }
    QString unit() const { return value.unit; }
    Error error() const { return failure; }
    Decimal::Error arithmeticError() const { return reason; }
    QString fullText() const { return value.text; }
    QString display(int significantDigits) const;
    QString display() const { return preview; }

private:
    friend class Target;
    Calculation(Error error, Decimal::Error reason = Decimal::Error::None)
        : failure(error), reason(reason) {}
    Calculation(Error error, const QString &token, int count = 0)
        : token(token), count(count), failure(error), reason(Decimal::Error::None) {}
    Calculation at(int position) {
        index = position;
        return *this;
    }
    int index = -1;
    QString token;
    int count = 0;
    Error failure;
    Decimal::Error reason;
    Backend::Value value;
    QString preview;
};

enum class Acceptance { Accepted, Invalid, Stale, Editing, Full };

// Capture on the backend thread before submitting a request. Keep this target
// with that request through review and accept on the same thread.
class Target {
public:
    explicit Target(Backend &backend);
    bool current() const { return backend && revision == backend->revision; }
    Acceptance accept(const Calculation &calculation) const;

private:
    QPointer<Backend> backend;
    quint64 revision;
};
}
