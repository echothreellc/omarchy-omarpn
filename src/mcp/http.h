#pragma once

#include <QElapsedTimer>
#include <QMap>
#include <QTcpServer>
#include <QThreadPool>
#include <atomic>
#include <functional>
#include <variant>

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
struct Work {
    std::function<Response(const std::atomic_bool &, QDeadlineTimer)> run;
    Response timeout;
};
using Dispatch = std::variant<Response, Work>;
Dispatch protocol(const Request &request, bool legacy);

class Credential;
int admission(const Request &request, unsigned port, const Credential &credential);

// One HTTP/1.1 request per connection. Admission runs before body collection.
class Listener final : public QTcpServer {
public:
    using Handler = std::function<int(const Request &)>;
    Handler admit;
    std::function<Dispatch(const Request &)> complete;
    std::function<void(qint64, int, qint64, const QByteArray &)> observe;
    explicit Listener(bool parallel = true);
    bool submit(std::function<Response()> run, std::function<void(Response)> done);
    void shutdown();

private:
    void incomingConnection(qintptr descriptor) override;
    QThreadPool workers;
    int active = 0, outstanding = 0;
    QElapsedTimer clock;
    qint64 updated = 0, sequence = 0;
    int credits = 64'000;
};
}
