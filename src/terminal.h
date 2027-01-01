#pragma once
#include "notation.h"

#include "clisessions.h"
#include "clihelp.h"
#include "solver.h"
#include "restricted.h"

namespace Terminal {
QString configDirectory();
struct Setting {
    QString initial, range, option = {};
    QStringList values() const { return range.contains('|') ? range.split('|') : QStringList{}; }
};
struct Config {
    static const QMap<QString, Setting> &registry();
    static QString path();
    QMap<QString, QString> saved;
    QString value(const QString &key) const;
    bool read(QTextStream &errors);
    bool write(const QString &key, const QString &value, QTextStream &errors,
               bool reload = false, bool *credentialCleared = nullptr);
    void displayOptions(Backend &engine) const;
    Backend::SessionDefaults defaults;
    QString session;
    QString color = "auto";
    QString prompt;
    bool enabled = true;
    bool highlight = true;
    int stackDepth = 10;
    int precision = 10;
    int historySize = 100;

    bool assign(const QString &key, const QString &value);
    void load(QTextStream &errors);
    void apply(Backend &engine, QString &name, bool fresh) const;
    bool colorsEnabled(bool noColor) const;
};

struct Evaluation {
    QString report, token, error, path;
    qsizetype line = 0;
    QString completed = {};
    bool ok() const { return error.isEmpty(); }
};

// Batch evaluation never touches interactive history or session files.
Evaluation evaluate(Backend &engine, const QString &line, bool record = false, Mode sourceMode = Mode::Rpn);
struct TestRun {
    QString error;
    QStringList stack, display;
};
TestRun runCopy(const Backend &live, const Backend::DefinitionEdit &edit,
                const std::function<void(Backend &)> &attach = {}, Backend::Observer observer = {});
// Project canonical instruction ranges onto a frozen editor revision.
struct SourceMap {
    QList<Backend::SourceRange> ranges;
    QMap<int, int> firstOnLine;
    SourceMap(const QString &canonical, const QString &draft, const QList<Backend::SourceRange> &sites);
};
enum class Resume { Into, Over, Out, Continue, Stop };
using Pause = std::function<Resume(const Backend &, const QList<Backend::DebugFrame> &,
                                   const QString &error, bool caught)>;
using Breakpoint = std::function<bool(const Backend::DebugFrame &)>;
Backend::Observer debugger(Pause pause, Breakpoint breakpoint = {});
Evaluation runScript(Backend &engine, const QString &path, bool record = false);
CommandHelp paletteHelp(const Backend &engine, const QString &topic);
QString modelCommandLabel(const QString &command);
CommandHelp lookupHelp(const Backend &engine, const QString &topic);

enum class Action { None, Display, Results, History, Help, LlmStatus, Quit };
struct Reply {
    Action action = Action::None;
    Evaluation evaluation;
    bool stored = false;
    int level = 0;
    int historyStart = 0;
    QString topic;
    QList<Backend::ResultRow> results;
};

enum class IdleKey { Enter, Backspace };

class Workspace {
public:
    Workspace(Backend &engine, Config &config, QTextStream &output, QTextStream &errors,
              bool enableStartup, bool full = false);
    using Mode = Terminal::Mode;
    Mode mode = Mode::Rpn;
    QString modeLabel() const;
    Mode historyMode(int index, Mode fallback) const;
    Config &preferences;
    const Config launch;
    Llm::Client llm;
    Llm::Client::Confirm confirmModel;
    Llm::Client::Wait waitForModel;
    QTextStream &output, &errors;
    std::function<bool(const QString &)> confirm;
    QString settingDetails(const QString &name, bool changesOnly = false) const;
    bool configure(const QString &args);
    bool askConfigured() const;
    QString askBlocker() const;
    QString askStatus() const;
    std::function<QString(const QString &)> formatAskStatus, formatTestResult;
    QString askSetup(QStringList *completed = nullptr) const;
    QString configureAsk(const QString &command);
    CliSessions sessions;
    std::function<void(const QString &)> onExpansion;
    Evaluation startup(Backend &target) const;
    struct EditResult { QString error; bool persisted = false; };
    EditResult editDefinition(const QString &session, const Backend::DefinitionEdit &edit);
    // Capture the destination before inference. Only the reviewed tokens can
    // reach history, and only after the corresponding value has been pushed.
    std::function<std::optional<QString>(const QString &, const QString &)> clarifyStory;
    std::function<void(int, int)> storyProgress;
    // Benchmarks reserve a call before dispatch and observe only validated
    // status and usage. Interactive clients leave these hooks empty.
    std::function<void(const QString &, const Llm::Response &, qint64)> decisionAttempt;
    std::function<bool()> reserveStoryCall;
    std::optional<Knowledge::FunctionMode> benchmarkFunctions;
    bool benchmarkSkipExamples = false;
    bool benchmarkInterpretation = false;
    QJsonObject benchmarkSchema;
    std::function<void(const QString &, const Llm::Response &, const Knowledge::Selection &)> storyAttempt;
    Llm::Solution solveStory(QString question, bool interactive = false);
    quint64 beginStory();
    enum class StorySource { Provider, Edit };
    std::optional<Restricted::Calculation> reviewStory(quint64 id, const QStringList &tokens,
                                                       StorySource source = StorySource::Provider);
    enum class StoryStatus { Reviewed, Accepted, PreviewOnly, Invalid, Stale, Editing, Full, SaveFailed };
    StoryStatus editStory(Llm::Solution &proposal, const QString &expression, QString *diagnostic = nullptr);
    StoryStatus acceptStory(quint64 id);
    void discardStory();
    Reply idle(IdleKey key);
    Reply submit(QString line, std::optional<Mode> recalled = {});

private:
    bool configure(const QString &args, QTextStream &output, QTextStream &errors);
    struct Story {
        Restricted::Target target;
        QString session;
        std::optional<Restricted::Calculation> calculation;
        QString expression;
        QStringList rejected = {};
    };
    QMap<QString, QMap<QString, Llm::Client::Usage>> inactiveUsage;
    quint64 storyId = 0;
    std::optional<Story> story;
    Backend &engine;
    Reply transfer(const QString &line);
    bool enableStartup, full;
};
}
