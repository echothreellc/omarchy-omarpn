#pragma once
#include "llm.h"

namespace Terminal::Llm {
inline constexpr int promptRevision = 12;
inline constexpr int schemaRevision = 4;
inline constexpr int catalogRevision = 2;

enum class Outcome { Failed, Solved, Clarification, Unsupported };
struct Solution {
    Outcome outcome = Outcome::Failed;
    Error error = Error::Invalid;
    quint64 id = 0;
    bool repaired = false;
    QString text, unit, result, angle;
    QStringList assumptions, tokens;
    QString verifiedUnit;
    QString review(const QString &question = {}) const;
};
Solution parseProposal(const QString &content, bool physical = false);
Request storyRequest(const QString &question);
}
