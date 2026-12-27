#pragma once

#include "llm.h"

namespace Terminal::Llm {
inline bool acceptsPrompt(const std::wstring &text) {
    const auto answer = QString::fromStdWString(text).toLower();
    return answer == "y" || answer == "yes";
}

enum class ConsentStyle { Plain, Heading, Secure, Warning, Cost };

// Both terminals show the exact configured destination. Never read the credential.
template<class Line, class Field>
void questionPrompt(const QuestionDestination &target, Line line, Field field) {
    line(QObject::tr("Allow sending questions to this provider?"), ConsentStyle::Heading);
    if (target.keyVariable.isEmpty()) line({});
    field(QObject::tr("Provider"), target.provider == "ollama" ? "Ollama" : "OpenAI-compatible");
    field(QObject::tr("Server URL"), target.url.toString(QUrl::FullyEncoded));
    const bool tls = target.url.scheme() == "https";
    field(QObject::tr("Connection"), tls ? QObject::tr("Encrypted (HTTPS)") : QObject::tr("Unencrypted (HTTP)"),
          tls ? ConsentStyle::Secure : ConsentStyle::Warning);
    if (!target.keyVariable.isEmpty()) field(QObject::tr("API key variable"), target.keyVariable);
    line({});
    if (!target.solver.isEmpty()) field(QObject::tr("Solver model"), target.solver);
    if (!target.decision.isEmpty()) field(QObject::tr("Decision model"), target.decision);
    if (!target.embedding.isEmpty()) field(QObject::tr("Embedding model"), target.embedding);
    line({});
    line(QObject::tr("The provider receives your question and any revisions you submit."));
    line(QObject::tr("Permission covers /ask and /llm retrieval test."));
    line(QObject::tr("Access lasts until settings change or the session ends."));
    line({});
    if (!tls) line(QObject::tr("Unencrypted HTTP. Questions and any API key travel in clear text."), ConsentStyle::Warning);
    line(QObject::tr("Charges may apply."), ConsentStyle::Cost);
    line({});
    line(QObject::tr("Allow sending questions? [y/N]"), ConsentStyle::Heading);
}
}
