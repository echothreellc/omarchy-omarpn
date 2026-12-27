// Disposable test endpoint. No tools, credentials or user data.
#include "http.h"
#include <QCoreApplication>
#include <cstdio>

int main(int argc, char **argv) {
    QCoreApplication app(argc, argv);
    Mcp::Listener server;
    server.admit = [](const auto &) { return 0; };
    server.complete = [](const auto &) { return Mcp::Response{204}; };
    if (!server.listen(QHostAddress::LocalHost, 0)) return 1;
    std::printf("%u\n", unsigned(server.serverPort()));
    std::fflush(stdout);
    return app.exec();
}
