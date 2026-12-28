#include "console.h"
#include "protocol.h"

#include <QJsonDocument>
#include <fcntl.h>
#include <poll.h>
#include <sys/socket.h>
#include <sys/stat.h>
#include <unistd.h>

namespace Mcp {
Console::Console(bool useJson) : json(useJson) {
    // Do not change file status flags on the launching terminal or pipe.
    struct stat info{};
    if (fstat(STDERR_FILENO, &info) == 0) {
        socket = S_ISSOCK(info.st_mode);
        if (socket || S_ISREG(info.st_mode)) fd = dup(STDERR_FILENO);
#ifdef __APPLE__
        else fd = dup(STDERR_FILENO);
#else
        else fd = open("/proc/self/fd/2", O_WRONLY | O_CLOEXEC | O_NOCTTY | O_NONBLOCK);
#endif
    }
    clock.start();
    retry.setInterval(50);
    QObject::connect(&retry, &QTimer::timeout, &retry, [this] { flush(); });
}

Console::~Console() {
    if (fd >= 0) close(fd);
}

void Console::flush() {
    while (!pending.isEmpty()) {
        auto &line = pending.head();
#ifdef __APPLE__
        // Darwin duplicates the original file description via /dev/fd.
        // Check pipe capacity without changing the launcher's flags.
        pollfd output{fd, POLLOUT, 0};
        if (!socket && fd >= 0 && poll(&output, 1, 0) == 0) {
            retry.start();
            return;
        }
#endif
        const auto n = socket ? send(fd, line.constData(), line.size(), MSG_DONTWAIT | MSG_NOSIGNAL)
                              : write(fd, line.constData(), line.size());
        if (n < 0 && errno == EINTR) continue;
        if (n < 0 && (errno == EAGAIN || errno == EWOULDBLOCK)) {
            if (!retry.isActive()) retry.start();
            return;
        }
        if (n <= 0) {
            dropped += pending.size();
            pending.clear();
        } else if (n == line.size()) pending.dequeue();
        else line.remove(0, n);
    }
    retry.stop();
}

void Console::event(const QString &name, QJsonObject fields, bool priority) {
    const auto now = clock.elapsed();
    if (now - window >= 1000) {
        emitted = 0;
        window = now;
    }
    if (!priority && (pending.size() >= 255 || emitted >= 128)) {
        ++dropped;
        return;
    }
    ++emitted;
    fields.insert("uptime_ms", now);
    if (dropped) fields.insert("dropped", dropped);
    QByteArray line;
    if (json) {
        fields.insert("event", name);
        line = QJsonDocument(fields).toJson(QJsonDocument::Compact);
    } else {
        line = name.toLatin1();
        for (auto it = fields.begin(); it != fields.end(); ++it)
            line += " " + it.key().toLatin1() + "=" + it.value().toVariant().toString().toLatin1();
    }
    if (line.size() >= 1024) {
        ++dropped;
        return;
    }
    pending.enqueue(line + '\n');
    if (!retry.isActive() || priority) flush();
}

void Console::traceWarning() {
    event("WARNING", {{"trace", "enabled, synthetic data only. Validated calculations are visible."}}, true);
}

void Console::ready(unsigned port, bool persistent) {
    event("ready", {{"url", QString("http://127.0.0.1:%1/mcp").arg(port)},
                    {"auth", persistent ? "persistent" : "ephemeral"},
                    {"warning", "Plain HTTP does not verify server identity. Trust all local port owners or use stdio or Unix sockets."}}, true);
}

void Console::ready(const QString &transport, const QString &name) {
    stream = true;
    QJsonObject fields{{"transport", transport}};
    if (!name.isEmpty()) fields.insert("name", name);
    event("ready", fields, true);
}

void Console::failure(const char *status) {
    event("startup_failed", {{"status", status}}, true);
}

void Console::connection(qint64 id, int status, qint64 elapsed, const Activity &activity) {
    const auto &method = activity.method;
    QJsonObject fields{{"request", id}, {"elapsed_ms", elapsed}};
    if (status == 0) {
        ++connections;
        event("connected", fields);
    } else if (status == 100 || status == -2) {
        fields.insert("tool", QString::fromLatin1(activity.tool));
        if (status == -2) ++cancelled;
        event(status == 100 ? "started" : "cancelled", fields);
    } else if (status == -1) {
        event("disconnected", fields);
    } else {
        if (!stream) fields.insert("http", status);
        if (status == 200 || status == 202) {
            ++admitted;
            if (!method.isEmpty()) fields.insert("method", QString::fromLatin1(method));
            if (method == "tools/call") {
                fields.insert("tool", QString::fromLatin1(activity.tool));
                fields.insert("tokens", activity.tokens);
                if (activity.code.isEmpty()) {
                    ++succeeded;
                    fields.insert("status", "ok");
                } else {
                    ++failed;
                    fields.insert("status", "error");
                    fields.insert("code", QString::fromLatin1(activity.code));
                }
                event("finished", fields);
                if (!json && !activity.trace.isEmpty())
                    event("trace", {{"request", id}, {"rpn", QString::fromLatin1(activity.trace)}});
            } else event(method == "server/discover" ? "discovery" : "accepted", fields);
        } else {
            ++rejected;
            fields.insert("status", status == 401 ? "unauthorized" : "refused");
            event("rejected", fields);
        }
    }
}

void Console::shutdown() {
    event("shutdown", {{"connections", connections}, {stream ? "accepted" : "authenticated", admitted},
                       {"ok", succeeded}, {"failed", failed}, {"cancelled", cancelled}, {"rejected", rejected}, {"dropped", dropped}}, true);
}
}
