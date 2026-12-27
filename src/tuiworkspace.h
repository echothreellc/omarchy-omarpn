#pragma once
#include "terminal.h"
#include "terminalinput.h"
#include "tuiscreen.h"

namespace Tui {
class Program;
Terminal::Llm::Approval confirmProvider(Screen &screen, const Terminal::Llm::QuestionDestination &destination);
void waitForReply(Screen &screen, Terminal::Llm::Client &client, const QString &body);
class Workspace {
public:
    Workspace(Backend &engine, Terminal::Workspace &commands, bool full, bool fresh, const Terminal::Config &config, Program &program);
    void refresh();
    bool paletteReady();
    void privateInput(Screen &screen);
    bool input(Event event, Screen &screen, QTextStream &output, QString &messages);
    View view;
    Draft draft;

private:
    static void toggleBreakpoint(SourceView &source, const Terminal::SourceMap &map, int line);
    Terminal::TestRun debug(SourceView &source, Screen &screen);
    void programActions(Event event, Screen &screen);
    void selectProgram(const QString &name);
    void sourceInput(Event event, Screen &screen, QTextStream &output, QString &messages);
    void finishEdit(QTextStream &output, QString &messages);
    void gridInput(Event event, Screen &screen, QTextStream &output, QString &messages);
    void panelInput(Event event, Screen &screen, QTextStream &output, QString &messages);
    QElapsedTimer browserRefresh;
    void sessionInput(Event event, Screen &screen, QTextStream &output, QString &messages);
    void sessionPreview(bool refresh);
    void openPanel(const QString &name);
    void help();
    bool editProposal(Screen &screen, Terminal::Llm::Solution &proposal);
    std::optional<QString> readAnswer(Screen &screen, const QString &prompt, const QString &initial = {}, bool retrieval = false);
    void askStory(Screen &screen, const QString &initial, bool inlineQuestion = false);
    Binding browse(Event event, int height);
    void search(Event event);
    void externalEditor(Screen &screen);
    Terminal::BackspaceGuard backspace;
    QElapsedTimer paletteDelay;
    void updatePalette(bool immediate);
    void complete();
    void acceptCompletion();
    size_t prefixStart = 0, prefixEnd = 0;
    void recall(int step);
    QString submission();
    void present(const Terminal::Reply &reply, QTextStream &output);

    Program &program;
    Backend &engine;
    Terminal::Workspace &commands;
    bool full, fresh;
    const Terminal::Config &config;
    int historyIndex = -1;
    Draft saved;
};
}
