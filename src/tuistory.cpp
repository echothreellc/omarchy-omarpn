#include "tuiworkspace.h"
#include <QCoreApplication>
#include <QRegularExpression>
#include <QScopedValueRollback>

namespace Tui {
// Hand off at the first separator, before recall, history expansion or
// multiline parsing can see question text. This also handles bracketed paste.
void Workspace::privateInput(Screen &screen) {
    if (draft.text.size() < 5 || draft.text.find(L'/') == std::wstring::npos) return;
    static const QRegularExpression prefix(R"(^\s*/ask\s+)");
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
    askStory(screen, line.mid(end));
}

static std::optional<QString> readAnswer(Screen &screen, const QString &prompt, const QString &initial = {}) {
    Draft input;
    input.set(initial);
    int scroll = 0;
    const auto footer = QObject::tr("Enter  Submit") + "   Esc  " + QObject::tr("Cancel");
    while (true) {
        auto event = screen.storyEvent(prompt, footer, scroll, &input);
        if (event.key == Key::Cancel) return {};
        if (event.key == Key::Enter) return QString::fromStdWString(input.text).trimmed();
        if (event.key == Key::Newline) continue;
        for (auto &c : event.paste) if (c == L'\n') c = L' ';
        input.edit(event);
    }
}

void Workspace::askStory(Screen &screen, const QString &initial) {
    using namespace Terminal::Llm;
    const auto question = readAnswer(screen, QObject::tr("Question"), initial);
    view.message.clear();
    if (!question || question->isEmpty()) return;

    // Limit these callbacks to the conversation. Diagnostics retain their own UI.
    QScopedValueRollback consent(commands.confirmModel);
    commands.confirmModel = [&](const QString &prompt) {
        if (!screen.freshInput()) return false;
        Draft answer;
        int scroll = 0;
        while (true) {
            const auto event = screen.storyEvent(prompt, "↑↓  " + QObject::tr("Scroll") + "   Esc  " +
                                                QObject::tr("Cancel"), scroll, &answer, false, true);
            if (event.key == Key::Cancel || event.key == Key::Paste) return false;
            if (event.key == Key::Enter) return answer.text == L"y" || answer.text == L"yes";
            if (event.key == Key::Text || event.key == Key::Backspace) answer.edit(event);
        }
    };
    QScopedValueRollback wait(commands.waitForModel);
    QScopedValueRollback progress(commands.storyProgress);
    QScopedValueRollback clarify(commands.clarifyStory);
    QString status;
    commands.storyProgress = [&](int call, int limit) {
        status = QObject::tr("Solver request %1 of up to %2. Ctrl+C or Esc cancels.").arg(call).arg(limit);
    };
    commands.waitForModel = [&](Client &client) {
        QElapsedTimer timer;
        timer.start();
        int scroll = 0;
        while (client.busy()) {
            QCoreApplication::processEvents();
            if (!client.busy()) break;
            const auto ms = timer.elapsed();
            const auto footer = QString("%1  %2 s   Esc  %3").arg(QString("|/-\\")[(ms / 125) % 4])
                .arg(ms / 1000., 0, 'f', 1).arg(QObject::tr("Cancel"));
            if (screen.storyEvent(status + "\n" + *question, footer, scroll, nullptr, true).key == Key::Cancel)
                break;
        }
    };
    commands.clarifyStory = [&](const QString &prompt) -> std::optional<QString> {
        if (!screen.freshInput()) return {};
        return readAnswer(screen, prompt + "\n" + *question);
    };
    auto proposal = commands.solveStory(*question);
    if (proposal.error != Error::None) {
        view.message = failure(proposal.error);
        return;
    }
    int scroll = 0;
    while (screen.storyEvent(proposal.review() + "\n" + *question, "Esc", scroll).key != Key::Cancel) {}
    commands.discardStory();
    commands.llm.clearInspection();
}
}
