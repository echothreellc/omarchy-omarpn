#pragma once
#include "llm.h"

namespace Terminal::Llm {
inline constexpr int promptRevision = 5;
inline constexpr int schemaRevision = 3;
inline constexpr int catalogRevision = 2;

enum class Outcome { Failed, Solved, Clarification, Unsupported };
struct Solution {
    Outcome outcome = Outcome::Failed;
    Error error = Error::Invalid;
    quint64 id = 0;
    bool repaired = false;
    QString text, unit, result, angle;
    QStringList assumptions, tokens, groups;
    QString targetUnit, verifiedUnit;
    QString review(const QString &question = {}) const;
};
Solution parseProposal(const QString &content);
Request storyRequest(const QString &question);
}
