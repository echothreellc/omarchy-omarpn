#include "budgets.h"
#include "http.h"

#include <QNetworkProxy>
#include <QTcpSocket>
#include <QTimer>
#include <QPointer>
#include <memory>
#include <llhttp.h>
#include <unistd.h>

namespace Mcp {
namespace {
constexpr int headerLimit = 16384, bodyLimit = requestBytes;
constexpr int idleMs = 15000, receiveMs = 5000, writeMs = 5000;

const char *reason(int status) {
    switch (status) {
    case 200: return "OK";
    case 202: return "Accepted";
    case 204: return "No Content";
    case 400: return "Bad Request";
    case 401: return "Unauthorized";
    case 403: return "Forbidden";
    case 404: return "Not Found";
    case 405: return "Method Not Allowed";
    case 406: return "Not Acceptable";
    case 408: return "Request Timeout";
    case 413: return "Content Too Large";
    case 414: return "URI Too Long";
    case 415: return "Unsupported Media Type";
    case 417: return "Expectation Failed";
    case 429: return "Too Many Requests";
    case 431: return "Request Header Fields Too Large";
    case 500: return "Internal Server Error";
    default: return "Service Unavailable";
    }
}

class Connection final : public QTcpSocket {
    Listener &server;
    const qint64 id;
    QElapsedTimer elapsed;
    QTimer timer;
    llhttp_t parser{};
    Request request;
    QByteArray line, name, value;
    int headerBytes = 0, wireBytes = 0;
    bool started = false, headersDone = false, writing = false;
    int rejection = 400;
    std::shared_ptr<std::atomic_bool> cancelled;
    Response timeout{504};

    static Connection &self(llhttp_t *p) {
        return *static_cast<Connection *>(p->data);
    }

    static llhttp_settings_t callbacks() {
        llhttp_settings_t settings;
        llhttp_settings_init(&settings);
        settings.on_url = [](llhttp_t *p, const char *s, size_t n) {
            self(p).request.target.append(s, n);
            return 0;
        };
        settings.on_header_field = [](llhttp_t *p, const char *s, size_t n) {
            if (p->flags & F_TRAILING) return int(HPE_USER);
            self(p).name.append(s, n);
            return 0;
        };
        settings.on_header_value = [](llhttp_t *p, const char *s, size_t n) {
            self(p).value.append(s, n);
            return 0;
        };
        settings.on_header_value_complete = [](llhttp_t *p) {
            auto &c = self(p);
            auto &headers = c.request.headers;
            const auto key = c.name.toLower();
            if (headers.contains(key)) return -1;
            if (headers.size() >= 64) {
                c.rejection = 431;
                return -1;
            }
            headers.insert(key, c.value.trimmed());
            c.name.clear();
            c.value.clear();
            return 0;
        };
        settings.on_headers_complete = [](llhttp_t *p) {
            auto &c = self(p);
            if (p->http_major != 1 || p->http_minor != 1 || p->upgrade) return -1;
            c.request.method = llhttp_method_name(static_cast<llhttp_method_t>(p->method));
            const auto &headers = c.request.headers;
            if (headers.contains("transfer-encoding") &&
                (headers.value("transfer-encoding").toLower() != "chunked" ||
                 headers.contains("content-length"))) return -1;
            if (headers.contains("trailer")) return -1;
            int status = 0;
            if (c.request.target.size() > 1024) status = 414;
            else if (p->content_length > bodyLimit) status = 413;
            else if (headers.contains("content-encoding")) status = 415;
            else if (headers.contains("expect")) status = 417;
            else status = c.server.admit(c.request);
            if (status) {
                c.rejection = status;
                return -1;
            }
            c.headersDone = true;
            return 0;
        };
        settings.on_chunk_header = [](llhttp_t *p) {
            auto &c = self(p);
            if (p->content_length <= size_t(bodyLimit - c.request.body.size())) return 0;
            c.rejection = 413;
            return -1;
        };
        settings.on_body = [](llhttp_t *p, const char *s, size_t n) {
            auto &c = self(p);
            if (n > size_t(bodyLimit - c.request.body.size())) {
                c.rejection = 413;
                return int(HPE_USER);
            }
            c.request.body.append(s, n);
            return 0;
        };
        settings.on_message_complete = [](llhttp_t *) { return int(HPE_PAUSED); };
        return settings;
    }

public:
    void reply(int status) { reply(Response{status}); }

    void reply(const Response &result) {
        if (result.body.size() > responseBytes) return reply(500);
        const auto status = result.status;
        writing = true;
        if (cancelled) cancelled->store(true);
        if (server.observe) server.observe(id, status, elapsed.elapsed(), result.activity);
        timer.start(writeMs);
        QByteArray response = "HTTP/1.1 " + QByteArray::number(status) + " " + reason(status) +
                              "\r\nConnection: close\r\nCache-Control: no-store\r\n";
        if (status != 204) response += "Content-Length: " + QByteArray::number(result.body.size()) + "\r\n";
        if (!result.body.isEmpty()) response += "Content-Type: application/json\r\n";
        if (status == 405) response += "Allow: POST\r\n";
        if (status == 401) response += "WWW-Authenticate: Bearer\r\n";
        write(response + "\r\n" + result.body);
        disconnectFromHost();
    }

private:
    void dispatch() {
        const QDeadlineTimer deadline(evaluationMs, Qt::PreciseTimer);
        auto result = server.complete(request);
        request = {}; // No credentials or HTTP buffers in the worker.
        if (auto *response = std::get_if<Response>(&result)) return reply(*response);
        auto &work = std::get<Work>(result);
        timeout = std::move(work.timeout);
        cancelled = std::make_shared<std::atomic_bool>(false);
        auto run = [stop = cancelled, deadline, task = std::move(work.run)] {
            if (stop->load() || deadline.hasExpired()) return Response{504};
            return task(*stop, deadline);
        };
        auto done = [socket = QPointer<Connection>(this), deadline](Response response) {
            if (!socket || socket->cancelled->load()) return;
            socket->reply(deadline.hasExpired() ? socket->timeout : response);
        };
        if (!server.submit(std::move(run), std::move(done))) return reply(503);
        if (server.observe) server.observe(id, 100, elapsed.elapsed(), timeout.activity);
        timer.start(int(deadline.remainingTime()));
    }

    void consume() {
        if (writing) return;
        if (cancelled) return reply(400);
        if (!started) {
            started = true;
            timer.start(receiveMs);
        }
        while (bytesAvailable()) {
            // Feed complete CRLF lines to the parser until admission. Enforce
            // wire limits even for whitespace the parser would otherwise skip.
            QByteArray bytes;
            if (!headersDone) {
                char ch;
                if (!getChar(&ch)) return;
                if (++headerBytes > headerLimit || line.size() >= 4096) return reply(431);
                line.append(ch);
                if (ch != '\n') continue;
                if (!line.endsWith("\r\n") || line.startsWith(' ') || line.startsWith('\t'))
                    return reply(400);
                bytes.swap(line);
            } else {
                bytes = read(4096);
                wireBytes += bytes.size();
                if (wireBytes > 2 * bodyLimit) return reply(413);
            }
            const auto result = llhttp_execute(&parser, bytes.constData(), bytes.size());
            if (result == HPE_PAUSED) {
                if (!headersDone || llhttp_get_error_pos(&parser) != bytes.constData() + bytes.size()
                    || bytesAvailable()) return reply(400);
                return dispatch();
            }
            if (result != HPE_OK) return reply(rejection);
        }
    }

public:
    Connection(Listener &owner, qint64 number) : QTcpSocket(&owner), server(owner), id(number) {
        elapsed.start();
        connect(this, &QTcpSocket::disconnected, this, [this] {
            timer.stop();
            if (cancelled && !cancelled->exchange(true) && server.observe)
                server.observe(id, -2, elapsed.elapsed(), timeout.activity);
            if (server.observe) server.observe(id, -1, elapsed.elapsed(), {});
        });
        static const auto settings = callbacks();
        llhttp_init(&parser, HTTP_REQUEST, &settings);
        parser.data = this;
        setReadBufferSize(4096);
        timer.setTimerType(Qt::PreciseTimer);
        timer.setSingleShot(true);
        connect(&timer, &QTimer::timeout, this, [this] {
            if (writing || !started) abort();
            else if (cancelled) reply(timeout);
            else reply(408);
        });
        connect(this, &QTcpSocket::readyRead, this, &Connection::consume);
        connect(this, &QTcpSocket::disconnected, this, &QObject::deleteLater);
        timer.start(idleMs);
    }
};
}

Listener::Listener(bool parallel) {
    workers.setMaxThreadCount(parallel ? 4 : 1);
    setProxy(QNetworkProxy::NoProxy);
    clock.start();
    setListenBacklogSize(32);
}

bool Listener::submit(std::function<Response()> run, std::function<void(Response)> done) {
    // Only the owning thread adjusts capacity. Abandoned jobs retain their
    // slot until the worker exits, even after an early timeout response.
    if (outstanding >= workers.maxThreadCount() + 16) return false;
    ++outstanding;
    workers.start([this, run = std::move(run), done = std::move(done)] {
        auto result = run();
        QMetaObject::invokeMethod(this, [this, done, result = std::move(result)] {
            --outstanding;
            done(result);
        }, Qt::QueuedConnection);
    });
    return true;
}

void Listener::shutdown() {
    close();
    for (auto *socket : findChildren<QTcpSocket *>(Qt::FindDirectChildrenOnly))
        socket->abort();
    workers.waitForDone();
}

void Listener::incomingConnection(qintptr descriptor) {
    const auto id = ++sequence;
    if (observe) observe(id, 0, 0, {});
    if (active >= 32 || !admit || !complete) {
        ::close(descriptor);
        if (observe) {
            observe(id, 503, 0, {});
            observe(id, -1, 0, {});
        }
        return;
    }
    const auto now = clock.elapsed();
    credits = qMin<qint64>(64000, credits + (now - updated) * 32);
    updated = now;
    auto *client = new Connection(*this, id);
    if (!client->setSocketDescriptor(descriptor)) {
        delete client;
        return;
    }
    ++active;
    connect(client, &QTcpSocket::disconnected, this, [this] { --active; });
    if (credits < 1000) client->reply(429);
    else credits -= 1000;
}
}
