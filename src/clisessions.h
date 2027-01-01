#pragma once

#include "backend.h"
#include <QLockFile>
#include <QTextStream>
#include <functional>
#include <memory>
#include <optional>

struct History {
    explicit History(int limit) : limit(limit) {}
    int limit;
    quint64 first = 1;
    QList<QByteArray> lines;
    QStringList modes;
    quint64 loadedThrough = 0;

    int lookup(const QByteArray &query) const;
    void append(const QByteArray &command, const QString &mode = {});
    QString label(int index) const;
};

class CliSessions {
public:
    using Startup = std::function<bool(Backend &)>;
    CliSessions(Backend &engine, const Backend::SessionDefaults &defaults, int historySize,
                const QString &defaultName, QTextStream &output, QTextStream &errors);
    static bool validName(const QString &name);
    static QStringList names();
    struct Preview {
        QString flags, details, error;
        QByteArray identity;
    };
    Preview preview(const QString &name, bool details = true) const;
    static void help(QTextStream &out);
    static QStringList completions(const QString &before, bool fresh);

    void updateDefaults(const Backend::SessionDefaults &next, const QString &name) {
        defaults.angle = next.angle;
        defaults.base = next.base;
        defaults.wordSize = next.wordSize;
        defaultName = name;
    }
    using Ask = std::function<bool(const QString &, QString &)>;
    bool start(QString &name, bool &fresh, const Ask &ask);
    bool open(const QString &name, const Ask &createPrompt = {});
    bool busy() const { return lockBusy; }
    bool persist();
    QString importSession(const QString &name, const QByteArray &data, const QList<QByteArray> &lines, const QStringList &modes = {});
    bool finish(const Ask &ask);
    void remember(const QByteArray &command, const QString &mode = {});
    // True when the caller should display the newly loaded stack.
    bool manage(const QString &arguments, const Startup &startup);
    const QString &name() const { return active; }
    const History &history() const { return commands; }

    std::function<void(const QByteArray &)> onAppend;
    std::function<void(const History &)> onReset;
    std::function<void(const QString &)> onRemoved;
    std::function<bool(const QString &name)> confirmDelete;

private:
    using Lock = std::unique_ptr<QLockFile>;
    Lock acquire(const QString &name);
    bool load(const QString &name, Backend &candidate, History &history, QByteArray &identity, QByteArray &bytes);
    bool create(const QString &name, const QByteArray &data, const QList<QByteArray> &lines, const QStringList &modes = {});
    bool change(const QString &name, bool createNew, const Startup &startup);
    void list();
    void info();
    void remove(const QString &name);
    void warnDefault(const QString &name);
    bool fail(const QString &message);

    Backend &engine;
    Backend::SessionDefaults defaults;
    History commands;
    QString defaultName, active;
    std::optional<QString> previous;
    Lock lock;
    bool lockBusy = false;
    QByteArray lastState, openedIdentity, historyBytes;
    QList<QPair<QByteArray, QString>> pending;
    QTextStream &out, &errors;
};
