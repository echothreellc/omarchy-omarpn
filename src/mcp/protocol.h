#pragma once

#include <QElapsedTimer>
#include <QMap>
#include <QDeadlineTimer>

#include <atomic>
#include <functional>
#include <variant>

namespace Mcp {
struct Request {
    QByteArray method, target;
    QMap<QByteArray, QByteArray> headers;
    QByteArray body;
};

// Operator metadata excludes protocol IDs, request headers and raw bodies.
struct Activity {
    QByteArray method{}, code{}, trace{};
    int tokens = -1;
    QByteArray tool{};
};

struct Response {
    int status;
    QByteArray body{};
    Activity activity{};
};
struct Work {
    std::function<Response(const std::atomic_bool &, QDeadlineTimer)> run;
    Response timeout;
};
using Dispatch = std::variant<Response, Work>;
struct Frame { QByteArray id, cancel; };
Dispatch protocol(const Request &request, bool legacy, bool trace, Frame *frame = nullptr);

}
