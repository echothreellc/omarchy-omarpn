#pragma once

#include "clisessions.h"
#include "clihelp.h"

namespace Terminal {
struct Config {
    Backend::SessionDefaults defaults;
    QString session;
    QString color = "auto";
    QString prompt;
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
Evaluation evaluate(Backend &engine, const QString &line, bool record = false);
Evaluation runScript(Backend &engine, const QString &path, bool record = false);
CommandHelp lookupHelp(const Backend &engine, const QString &topic);

enum class Action { None, Display, Results, History, Help, Quit };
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
    Workspace(Backend &engine, const Config &config, QTextStream &output, QTextStream &errors,
              bool enableStartup, bool full = false);
    CliSessions sessions;
    std::function<void(const QString &)> onExpansion;
    Evaluation startup(Backend &target) const;
    Reply idle(IdleKey key);
    Reply submit(QString line);

private:
    Backend &engine;
    bool enableStartup, full;
};
}
