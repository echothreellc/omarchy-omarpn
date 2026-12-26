#pragma once
#include "llm.h"

namespace Terminal::Llm {
inline constexpr int promptRevision = 1;
inline constexpr int schemaRevision = 1;
inline constexpr int catalogRevision = 1;

Request storyRequest(const QString &question);
}
