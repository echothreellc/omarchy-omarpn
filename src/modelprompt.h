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
    const auto choices = QObject::tr("Enter declines. Type y for this session or always to save.");
    if (!target.fingerprint.isEmpty()) {
        line(QObject::tr("Untrusted certificate"), ConsentStyle::Warning);
        field(QObject::tr("Server URL"), target.url.toString(QUrl::FullyEncoded));
        line(QObject::tr("SHA-256 fingerprint"), ConsentStyle::Heading);
        line(target.fingerprint);
        line({});
        line(QObject::tr("The issuer is untrusted. Verify this fingerprint with the server owner."));
        line(QObject::tr("An impostor could receive your questions and API key."), ConsentStyle::Warning);
        line({});
        line(choices);
        line(QObject::tr("Trust this certificate for this configuration?"), ConsentStyle::Heading);
        return;
    }
    const bool diagnostic = !target.diagnosticCommand.isEmpty();
    line(diagnostic ? QObject::tr("Public diagnostics") :
                 QObject::tr("Allow sending questions to this provider?"), ConsentStyle::Heading);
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
    if (diagnostic) {
        field(QObject::tr("Command"), target.diagnosticCommand);
        field(target.fullBuild ? QObject::tr("Full build requests") : QObject::tr("Planned requests"),
              QString::number(target.requests));
        if (!target.probeText.isEmpty()) field(QObject::tr("Sample text"), target.probeText);
        line({});
        line(QObject::tr("Covers model listing, tests, public samples and index maintenance."));
        line(QObject::tr("This does not authorize questions."));
    } else {
        line(QObject::tr("The provider receives your question and any revisions you submit."));
        line(QObject::tr("Permission covers /ask and /llm retrieval test."));
    }
    line({});
    if (!tls) {
        line(diagnostic ? QObject::tr("Unencrypted HTTP. Requests and any API key travel in clear text.") :
                     QObject::tr("Unencrypted HTTP. Questions and any API key travel in clear text."), ConsentStyle::Warning);
    }
    line(QObject::tr("Charges may apply."), ConsentStyle::Cost);
    line({});
    line(choices);
    line(diagnostic ? QObject::tr("Allow public diagnostics?") :
                 QObject::tr("Allow sending questions?"), ConsentStyle::Heading);
}
}
