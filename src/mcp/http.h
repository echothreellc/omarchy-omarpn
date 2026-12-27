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

// One HTTP/1.1 request per connection. Admission runs before body collection.
class Listener final : public QTcpServer {
public:
    using Handler = std::function<int(const Request &)>;
    Handler admit, complete;
    Listener();

private:
    void incomingConnection(qintptr descriptor) override;
    int active = 0;
    QElapsedTimer clock;
    qint64 updated = 0;
    int credits = 64'000;
};
}
