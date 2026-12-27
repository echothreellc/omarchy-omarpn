#pragma once

#include <QByteArray>

namespace Mcp {
class Credential {
public:
    Credential() = default;
    Credential(const Credential &) = delete;
    Credential &operator=(const Credential &) = delete;
    ~Credential();
    bool create(unsigned port);
    bool load(const QByteArray &path);
    bool accepts(const QByteArray &authorization) const;

private:
    int directory = -1, lock = -1, file = -1;
    QByteArray name;
    char token[64]{};
};
}
