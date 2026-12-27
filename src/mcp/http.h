#pragma once

#include <QElapsedTimer>
#include <QMap>
#include <QTcpServer>
#include <functional>

namespace Mcp {
struct Request {
    QByteArray method, target;
    QMap<QByteArray, QByteArray> headers;
    QByteArray body;
};

class Credential;
int admission(const Request &request, unsigned port, const Credential &credential);

// One HTTP/1.1 request per connection. Admission runs before body collection.
class Listener final : public QTcpServer {
public:
    using Handler = std::function<int(const Request &)>;
    Handler admit, complete;
    std::function<void(qint64, int, qint64)> observe;
    Listener();
    void shutdown();

private:
    void incomingConnection(qintptr descriptor) override;
    int active = 0;
    QElapsedTimer clock;
    qint64 updated = 0, sequence = 0;
    int credits = 64'000;
};
}
