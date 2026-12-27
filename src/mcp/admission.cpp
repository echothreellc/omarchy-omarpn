#include "credential.h"
#include "http.h"

#include <QRegularExpression>

namespace Mcp {
namespace {
bool acceptsBoth(const QByteArray &header) {
    bool json = false, stream = false;
    static const QRegularExpression quality(R"(^q\s*=\s*(0(?:\.[0-9]{0,3})?|1(?:\.0{0,3})?)$)");
    for (const auto &entry : header.toLower().split(',')) {
        const auto parts = entry.split(';');
        const auto type = parts.first().trimmed();
        if (type != "application/json" && type != "text/event-stream") continue;
        if (parts.size() > 2) return false;
        if (parts.size() == 2) {
            const auto match = quality.match(QString::fromLatin1(parts.last().trimmed()));
            if (!match.hasMatch() || match.captured(1).toDouble() == 0) return false;
        }
        if (type == "application/json") json = true;
        else stream = true;
    }
    return json && stream;
}
}

int admission(const Request &request, unsigned port, const Credential &credential) {
    const auto &headers = request.headers;
    if (headers.contains("origin")) return 403;
    if (headers.value("host") != "127.0.0.1:" + QByteArray::number(port)) return 400;
    if (request.target != "/mcp") return 404;
    if (request.method != "POST") return 405;
    const auto type = headers.value("content-type").toLower().split(';');
    if (type.first().trimmed() != "application/json" || type.size() > 2) return 415;
    if (type.size() == 2) {
        const auto param = type.last().trimmed();
        if (param != "charset=utf-8" && param != "charset=\"utf-8\"") return 415;
    }
    if (!acceptsBoth(headers.value("accept"))) return 406;
    if (!credential.accepts(headers.value("authorization"))) return 401;
    return 0;
}
}
