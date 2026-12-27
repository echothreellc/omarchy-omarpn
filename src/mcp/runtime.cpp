#include "runtime.h"

#include <QList>
#include <fcntl.h>
#include <unistd.h>

namespace Mcp {
constexpr int dirFlags = O_DIRECTORY | O_NOFOLLOW | O_CLOEXEC | O_RDONLY;

bool privateNode(int fd, mode_t expected) {
    struct stat info{};
    return fstat(fd, &info) == 0 && info.st_uid == geteuid() &&
           (info.st_mode & (S_IFMT | 07777)) == expected &&
           (S_ISDIR(info.st_mode) || info.st_nlink == 1);
}

// Anchor each lookup to its already checked parent. A root-owned sticky
// directory (e.g. /tmp) may contain the operator's private directory.
int openDirectory(const QByteArray &path) {
    if (!path.startsWith('/')) return -1;
    int fd = open("/", dirFlags);
    for (const auto &part : path.split('/')) {
        if (part.isEmpty()) continue;
        const int next = part == "." || part == ".." ? -1 : openat(fd, part, dirFlags);
        close(fd);
        struct stat info{};
        if (next < 0) return -1;
        if (fstat(next, &info) != 0 || (info.st_uid != 0 && info.st_uid != geteuid()) ||
            ((info.st_mode & 0022) && !(info.st_uid == 0 && (info.st_mode & S_ISVTX)))) {
            close(next);
            return -1;
        }
        fd = next;
    }
    if (privateNode(fd, S_IFDIR | 0700)) return fd;
    close(fd);
    return -1;
}

int runtimeDirectory(bool create) {
    const int parent = openDirectory(qgetenv("XDG_RUNTIME_DIR"));
    if (parent < 0) return -1;
    int directory = -1;
    if (!create || mkdirat(parent, "omarpn-mcp", 0700) == 0 || errno == EEXIST)
        directory = openat(parent, "omarpn-mcp", dirFlags);
    close(parent);
    if (privateNode(directory, S_IFDIR | 0700)) return directory;
    if (directory >= 0) close(directory);
    return -1;
}
}
