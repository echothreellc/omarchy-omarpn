#pragma once

#include <QByteArray>
#include <QSocketNotifier>
#include <memory>
#include <sys/stat.h>

namespace Mcp {
class Channels;

inline bool validName(const QByteArray &name) {
    if (name.isEmpty() || name.size() > 32) return false;
    for (auto i = 0; i < name.size(); ++i) {
        const char c = name[i];
        if ((c >= 'a' && c <= 'z') || (c >= 'A' && c <= 'Z') ||
            (c >= '0' && c <= '9') || (i && (c == '-' || c == '_'))) continue;
        return false;
    }
    return true;
}

class Local {
public:
    bool listen(const QByteArray &name, Channels &channels);
    ~Local();
private:
    int directory = -1, fd = -1;
    QByteArray file;
    struct stat created{};
    std::unique_ptr<QSocketNotifier> notifier;
};

int adapt(const QByteArray &name);
}
