#pragma once
#include <QByteArray>
#include <sys/stat.h>

namespace Mcp {
bool privateNode(int fd, mode_t expected);
int openDirectory(const QByteArray &path);
int runtimeDirectory(bool create);
}
