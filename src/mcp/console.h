#pragma once

#include <QElapsedTimer>
#include <QJsonObject>
#include <QQueue>
#include <QTimer>

namespace Mcp {
struct Activity;
class Console {
public:
    explicit Console(bool json);
    ~Console();
    void traceWarning();
    void ready(unsigned port, bool persistent);
    void ready(const QString &transport, const QString &name = {});
    void failure(const char *status);
    void connection(qint64 id, int status, qint64 elapsed, const Activity &activity);
    void shutdown();

private:
    void event(const QString &name, QJsonObject fields, bool priority = false);
    void flush();
    bool json, socket = false, stream = false;
    int fd = -1;
    QQueue<QByteArray> pending;
    QTimer retry;
    QElapsedTimer clock;
    qint64 window = 0, dropped = 0, connections = 0, rejected = 0, admitted = 0, cancelled = 0;
    qint64 succeeded = 0, failed = 0;
    int emitted = 0;
};
}
