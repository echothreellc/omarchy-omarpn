#pragma once

#include "solver.h"

// Manual 11G harness only. A parsed expression is never an executable solution.
namespace Interpretation {
inline constexpr int promptRevision = 2;
inline constexpr int schemaRevision = 1;

struct Reply {
    Terminal::Llm::Outcome outcome = Terminal::Llm::Outcome::Failed;
    QStringList quantities, tokens;
    QString target, text;
};

Reply parse(const QString &content, QString *rejection = nullptr);
QJsonObject validate(const Reply &reply, const QString &question, const QString &category, const QString &angle);
Terminal::Llm::Request request(const QString &question, Terminal::Knowledge::Selection selected,
                               const QString &category, const QString &angle, int budget);
}
