// Disposable test endpoint. No tools, credentials or user data.
#include "http.h"
#include <QCoreApplication>
#include <QThread>
#include <cstdio>

int main(int argc, char **argv) {
    QCoreApplication app(argc, argv);
    Mcp::Listener server;
    server.admit = [](const auto &) { return 0; };
    // Synthetic work is available only in this non-installed probe.
    static std::atomic_int active = 0, stopped = 0;
    server.complete = [](const Mcp::Request &request) -> Mcp::Dispatch {
        if (request.target == "/counts")
            return Mcp::Response{200, "[" + QByteArray::number(active.load()) + "," +
                                     QByteArray::number(stopped.load()) + "]"};
        if (request.target != "/work") return Mcp::Response{204};
        return Mcp::Work{[](const std::atomic_bool &cancelled, QDeadlineTimer) {
            ++active;
            for (int i = 0; i < 4000 && !cancelled.load(); ++i) QThread::msleep(1);
            if (cancelled.load()) {
                ++stopped;
                // Simulate delayed worker cleanup after the timeout.
                QThread::msleep(15);
            }
            --active;
            return Mcp::Response{204};
        }, Mcp::Response{408}};
    };
    if (!server.listen(QHostAddress::LocalHost, 0)) return 1;
    std::printf("%u\n", unsigned(server.serverPort()));
    std::fflush(stdout);
    return app.exec();
}
