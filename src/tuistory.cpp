#include "tuiworkspace.h"
#include "modelprompt.h"
#include <QCoreApplication>
#include <QRegularExpression>
#include <QScopedValueRollback>
#include <limits>

namespace Tui {
static bool confirmQuestions(Screen &screen, const Terminal::Llm::Client &client) {
    if (!screen.freshInput()) return false;
    const auto destination = client.questionDestination();
    Draft answer;
    int scroll = 0;
    const QStringList footer{QObject::tr("Enter  Submit"), "Esc  " + QObject::tr("Cancel"),
                             "↑↓  " + QObject::tr("Scroll")};
    while (true) {
        const auto event = screen.storyEvent({}, footer, scroll, &answer, Screen::StoryMode::Consent,
                                             nullptr, {}, nullptr, &destination);
        if (event.key == Key::Cancel || event.key == Key::Paste) return false;
        if (event.key == Key::Enter) return Terminal::Llm::acceptsPrompt(answer.text);
        if (event.key == Key::Text || event.key == Key::Backspace) answer.edit(event);
    }
}

// Hand off at the first separator, before recall, history expansion or
// multiline parsing can see question text. This also handles bracketed paste.
void Workspace::privateInput(Screen &screen) {
    if (draft.text.size() < 5) return;
    const auto start = draft.text.find_first_not_of(L" \t\n");
    if (start == std::wstring::npos || draft.text[start] != L'/') return;
    static const QRegularExpression prefix(R"(^\s*(?:/ask|/llm\s+retrieval\s+test)\s+)");
    const auto line = QString::fromStdWString(draft.text);
    const auto end = prefix.match(line).capturedEnd();
    if (end < 0) return;
    draft = {};
    saved = {};
    historyIndex = -1;
    paletteDelay.invalidate();
    view.candidates.clear();
    view.palette = View::NoPalette;
    view.review = false;
    if (line.trimmed().startsWith("/llm")) {
        const auto question = readAnswer(screen, {}, line.mid(end), true);
        if (question && !question->isEmpty()) {
            view.reportTitle = QObject::tr("Retrieval Test");
            view.reportScheme.clear();
            view.report = commands.llm.retrieval("test", *question,
                [&](const QString &) { return confirmQuestions(screen, commands.llm); }, commands.waitForModel).trimmed().split('\n');
        }
    } else askStory(screen, line.mid(end), true);
}

std::optional<QString> Workspace::readAnswer(Screen &screen, const QString &prompt, const QString &initial, bool retrieval) {
    Draft input;
    input.set(initial);
    int scroll = 0;
    QStringList footer{QObject::tr("Enter  Submit"), "Esc  " + QObject::tr("Cancel")};
    if (!prompt.isEmpty()) footer << "PgUp/PgDn  " + QObject::tr("Scroll");
    while (true) {
        auto event = prompt.isEmpty() ? screen.questionEvent(view, input, engine, retrieval)
                                      : screen.storyEvent(prompt, footer, scroll, &input);
        if (event.key == Key::Cancel) return {};
        if (event.key == Key::Enter) return QString::fromStdWString(input.text).trimmed();
        if (event.key == Key::Up || event.key == Key::Down) {
            input.vertical(screen.draftWidth(), event.key == Key::Up ? -1 : 1);
            continue;
        }
        if (event.key == Key::Newline) continue;
        for (auto &c : event.paste) if (c == L'\n') c = L' ';
        input.edit(event);
    }
}

void waitForReply(Screen &screen, Terminal::Llm::Client &client, const QString &body) {
    const auto mode = client.diagnosticStep().isEmpty() ? Screen::StoryMode::Waiting : Screen::StoryMode::Diagnostic;
    QElapsedTimer timer;
    timer.start();
    int scroll = 0;
    while (client.busy()) {
        QCoreApplication::processEvents();
        if (!client.busy()) break;
        const auto ms = timer.elapsed();
        const auto elapsed = QString("%1  %2 s").arg(QString("|/-\\")[(ms / 125) % 4])
            .arg(ms / 1000., 0, 'f', 1);
        const QStringList footer{elapsed, "Esc  " + QObject::tr("Cancel")};
        if (screen.storyEvent(body, footer, scroll, nullptr, mode).key == Key::Cancel) break;
    }
}

void Workspace::askStory(Screen &screen, const QString &initial, bool inlineQuestion) {
    using namespace Terminal::Llm;
    using Mode = Screen::StoryMode;
    view.message.clear();
    // Inline input is a private question, never a setup command. Consume it
    // before opening the config editor, including when entered by paste.
    const auto blocker = commands.askBlocker();
    if (!blocker.isEmpty() || !commands.askConfigured()) {
        if (inlineQuestion && !readAnswer(screen, {}, initial)) return;
        if (!blocker.isEmpty()) {
            view.reportTitle = "/ask";
            view.reportScheme.clear();
            view.report = blocker.split('\n');
            return;
        }
        Draft input;
        int scroll = 0;
        QString feedback;
        const QStringList footer{QObject::tr("Enter  Submit"), "Esc  " + QObject::tr("Cancel"),
                                 "↑↓  " + QObject::tr("Scroll")};
        while (!commands.askConfigured()) {
            QStringList completed;
            const auto setup = commands.askSetup(&completed);
            const auto event = screen.storyEvent(setup + feedback, footer, scroll,
                                                  &input, Mode::Setup, &engine, completed);
            if (event.key == Key::Cancel) return;
            if (event.key == Key::Enter) {
                const auto result = commands.configureAsk(QString::fromStdWString(input.text));
                feedback = "\n\n" + result;
                input = {};
                // The next frame clamps to the last page, keeping feedback visible.
                scroll = std::numeric_limits<int>::max();
                if (commands.askConfigured()) {
                    view.message = result.simplified() + "  " + QObject::tr("Setup complete. Run /ask again.");
                    return;
                }
            } else if (event.key != Key::Newline && event.key != Key::Up && event.key != Key::Down &&
                       event.key != Key::PageUp && event.key != Key::PageDown) {
                input.edit(event);
            }
        }
        return;
    }
    auto question = readAnswer(screen, {}, initial);
    if (!question || question->isEmpty()) return;

    // Limit these callbacks to the conversation. Diagnostics retain their own UI.
    QScopedValueRollback consent(commands.confirmModel);
    commands.confirmModel = [&](const QString &) {
        return confirmQuestions(screen, commands.llm);
    };
    QScopedValueRollback wait(commands.waitForModel);
    QScopedValueRollback progress(commands.storyProgress);
    QScopedValueRollback clarify(commands.clarifyStory);
    QString status;
    QScopedValueRollback embeddingProgress(commands.llm.progress);
    QString fallback;
    commands.llm.progress = [&](const QString &message) {
        status = message;
        if (message.startsWith("retrieval_fallback")) fallback = message + '\n';
    };
    commands.storyProgress = [&](int call, int limit) {
        status = fallback + QObject::tr("Solver request %1 of up to %2. Ctrl+C or Esc cancels.").arg(call).arg(limit);
    };
    commands.waitForModel = [&](Client &client) {
        const auto label = QObject::tr("Evaluating: %1").arg(*question);
        waitForReply(screen, client, status.isEmpty() ? label : label + "\n\n" + status);
    };
    commands.clarifyStory = [&](const QString &prompt, const QString &current) -> std::optional<QString> {
        if (!screen.freshInput()) return {};
        status.clear();
        fallback.clear();
        question = readAnswer(screen, prompt, current);
        return question;
    };
    auto proposal = commands.solveStory(*question, true);
    if (proposal.error != Error::None) {
        view.message = failure(proposal.error);
        return;
    }
    using Status = Terminal::Workspace::StoryStatus;
    if (!proposal.correction.isEmpty() && (!screen.freshInput() || !editProposal(screen, proposal))) {
        commands.discardStory();
        commands.llm.clearInspection();
        return;
    }
    const bool solved = proposal.outcome == Outcome::Solved;
    const bool session = config.value("llm_execution") == "session";
    int scroll = 0;
    bool burst = false;
    while (screen.freshInput()) {
        const auto body = proposal.review({});
        const Screen::Answer answer{proposal.answer(), true};
        while (true) {
            const auto footer = solved ? storyHints(session, screen.draftWidth() + 2)
                                       : QStringList{"Esc  " + QObject::tr("Close")};
            const auto event = screen.storyEvent(body, footer, scroll, nullptr, Screen::StoryMode::Normal,
                                                 nullptr, {}, solved ? &answer : nullptr);
            if (event.key == Key::Cancel) {
                commands.discardStory();
                commands.llm.clearInspection();
                return;
            }
            const bool more = screen.pendingInput();
            const bool isolated = !burst && !more;
            burst = more;
            if (!solved || !isolated) continue;
            if (event.key == Key::Text && (event.character == L'e' || event.character == L'E')) break;
            if (event.key != Key::Enter || !session) continue;
            const auto status = commands.acceptStory(proposal.id);
            if (status == Status::Accepted || status == Status::SaveFailed) {
                refresh();
                if (status == Status::SaveFailed)
                    view.message = QObject::tr("Result added to the stack, but the session could not be saved.");
            } else {
                view.message = status == Status::Full ? QObject::tr("Stack full") : QObject::tr("Calculation unavailable");
            }
            return;
        }
        if (!editProposal(screen, proposal)) break;
        scroll = 0;
    }
    commands.discardStory();
    commands.llm.clearInspection();
}

bool Workspace::editProposal(Screen &screen, Terminal::Llm::Solution &proposal) {
    using Status = Terminal::Workspace::StoryStatus;
    Draft editor;
    editor.set(proposal.tokens.join(' '));
    int scroll = 0;
    const auto original = QObject::tr("Original proposal") + "\n" +
                          (proposal.correction.isEmpty() ? proposal.review({}) : proposal.correction);
    Screen::Answer feedback;
    feedback.valid = proposal.correction.isEmpty();
    QString diagnostic = QObject::tr("Change the rejected RPN");
    QDeadlineTimer highlight(0);
    while (true) {
        const QStringList footer{feedback.valid ? QObject::tr("Enter  Review") : QObject::tr("Enter  Check"),
                                 "Esc  " + QObject::tr("Cancel"), "↑↓  " + QObject::tr("Scroll")};
        feedback.message = feedback.valid ? proposal.answer() : diagnostic;
        feedback.emphasized = !highlight.hasExpired();
        auto event = screen.storyEvent(original, footer, scroll, &editor, Screen::StoryMode::Edit, &engine, {}, &feedback);
        if (event.key == Key::Cancel) return false;
        if (event.key == Key::Enter) {
            if (feedback.valid) {
                proposal.correction.clear();
                return true;
            }
            highlight.setRemainingTime(450);
            continue;
        }
        if (event.key == Key::Newline || event.key == Key::Idle) continue;
        for (auto &c : event.paste) if (c == L'\n') c = L' ';
        const auto before = editor.text;
        editor.edit(event);
        if (before == editor.text) continue;
        highlight.setRemainingTime(0);
        const auto status = commands.editStory(proposal, QString::fromStdWString(editor.text), &diagnostic);
        feedback.valid = status == Status::Reviewed;
        if (status == Status::Stale) {
            view.message = QObject::tr("Calculation unavailable");
            return false;
        }
    }
}
}
