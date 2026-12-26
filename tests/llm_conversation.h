#pragma once
#include "terminal.h"
#include "llm_interpretation.h"

// Only linked into the fixture clients. Exercise the real conversation,
// review and persistence paths with structured replies from loopback.
namespace Interpretation {
// Explicit opt-in for a credential-free test server at exactly the port
// opened by the parent. Never authorize a user-configured destination.
inline bool fixtureEndpoint(const Terminal::Config &config) {
    const auto url = Terminal::Llm::endpoint(config.value("llm_url"));
    return url.scheme() == "http" && (url.host() == "127.0.0.1" || url.host() == "::1") &&
        url.toString() == qEnvironmentVariable("OMARPN_TEST_ORIGIN") &&
        config.value("llm_api_key_env").isEmpty() && config.value("llm_provider") == "ollama" &&
        config.value("llm_model") == "demo" && config.value("llm_decision_model") == "tev1" &&
        config.value("llm_embedding_model") == "embed";
}

inline Terminal::Llm::Solution fixtureProposal(const QString &content, const QString &question,
                                               const QString &category, const QString &angle) {
    using namespace Terminal::Llm;
    const auto parsed = parse(content);
    if (parsed.outcome == Outcome::Failed) return {};
    Solution result;
    result.error = Error::None;
    result.outcome = parsed.outcome;
    result.text = parsed.text;
    if (parsed.outcome != Outcome::Solved) return result;
    const auto checked = validate(parsed, question, category, angle);
    if (checked.value("kind") == "clarification") {
        result.outcome = Outcome::Clarification;
        result.text = "Please enter unambiguous decimal digits.";
        return result;
    }
    if (checked.value("kind") != "review") {
        result.correction = "Rejected: " + checked.value("reason").toString();
        result.tokens = parsed.tokens;
        return result;
    }
    QStringList mapping, constants, unused;
    for (const auto &binding : checked.value("bindings").toArray()) {
        const auto item = binding.toObject();
        mapping << item.value("name").toString() + " = " + item.value("quantity").toString();
    }
    for (const auto &value : checked.value("constants").toArray()) constants << value.toString();
    for (const auto &value : checked.value("unused").toArray())
        unused << value.toObject().value("source").toString();
    QStringList details{"Model interpretation: " + mapping.join(", ")};
    if (!constants.isEmpty()) details << "Formula constants: " + constants.join(", ");
    if (!unused.isEmpty()) details << "Unused numbers: " + unused.join(", ");
    details << "Proposed target: " + (parsed.target.isEmpty() ? QString("none") : parsed.target);
    result.text = details.join('\n');
    result.tokens = checked.value("expanded").toString().split(' ');
    return result;
}
}
