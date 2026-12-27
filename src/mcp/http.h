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

struct Response {
    int status;
    QByteArray body{};
    QByteArray method{}; // Only recognized methods may reach the console.
};
Response protocol(const Request &request);

class Credential;
int admission(const Request &request, unsigned port, const Credential &credential);

// One HTTP/1.1 request per connection. Admission runs before body collection.
class Listener final : public QTcpServer {
public:
    using Handler = std::function<int(const Request &)>;
    Handler admit;
    std::function<Response(const Request &)> complete;
    std::function<void(qint64, int, qint64, const QByteArray &)> observe;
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
