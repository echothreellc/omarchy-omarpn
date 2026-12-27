#include "credential.h"

#include <QList>
#include <fcntl.h>
#include <sodium.h>
#include <sys/file.h>
#include <sys/stat.h>
#include <unistd.h>

namespace Mcp {
namespace {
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
}

bool Credential::create(unsigned port) {
    const int parent = openDirectory(qgetenv("XDG_RUNTIME_DIR"));
    if (parent < 0) return false;
    if (mkdirat(parent, "omarpn-mcp", 0700) == 0 || errno == EEXIST)
        directory = openat(parent, "omarpn-mcp", dirFlags);
    close(parent);
    if (!privateNode(directory, S_IFDIR | 0700)) return false;

    const auto base = QByteArray::number(port);
    lock = openat(directory, (base + ".lock").constData(),
                  O_CREAT | O_RDWR | O_CLOEXEC | O_NOFOLLOW | O_NONBLOCK, 0600);
    if (!privateNode(lock, S_IFREG | 0600) || flock(lock, LOCK_EX | LOCK_NB) != 0)
        return false;

    name = base + ".token";
    unsigned char random[32];
    char hex[65];
    randombytes_buf(random, sizeof random);
    sodium_bin2hex(hex, sizeof hex, random, sizeof random);
    memcpy(token, hex, sizeof token);
    sodium_memzero(random, sizeof random);
    sodium_memzero(hex, sizeof hex);
    // Publish only a complete file. linkat fails if a stale name already exists.
    file = openat(directory, ".", O_TMPFILE | O_WRONLY | O_CLOEXEC, 0600);
    return file >= 0 && write(file, token, sizeof token) == sizeof token &&
           linkat(file, "", directory, name.constData(), AT_EMPTY_PATH) == 0 &&
           privateNode(file, S_IFREG | 0600);
}

bool Credential::load(const QByteArray &path) {
    const auto slash = path.lastIndexOf('/');
    if (slash <= 0) return false;
    const int parent = openDirectory(path.left(slash));
    if (parent < 0) return false;
    const int input = openat(parent, path.mid(slash + 1).constData(),
                             O_RDONLY | O_CLOEXEC | O_NOFOLLOW | O_NONBLOCK | O_NOCTTY);
    close(parent);
    if (input < 0) return false;
    char bytes[66];
    size_t used = 0;
    bool valid = privateNode(input, S_IFREG | 0600);
    while (valid && used < sizeof bytes) {
        const auto n = read(input, bytes + used, sizeof bytes - used);
        if (n < 0 && errno == EINTR) continue;
        if (n <= 0) {
            valid = n == 0;
            break;
        }
        used += n;
    }
    close(input);
    valid = valid && (used == 64 || (used == 65 && bytes[64] == '\n'));
    for (size_t i = 0; valid && i < sizeof token; ++i)
        valid = (bytes[i] >= '0' && bytes[i] <= '9') || (bytes[i] >= 'a' && bytes[i] <= 'f');
    if (valid) memcpy(token, bytes, sizeof token);
    sodium_memzero(bytes, sizeof bytes);
    return valid;
}

Credential::~Credential() {
    sodium_memzero(token, sizeof token);
    if (file >= 0) {
        struct stat owned{}, current{};
        if (!fstat(file, &owned) && !fstatat(directory, name.constData(), &current, AT_SYMLINK_NOFOLLOW)
            && owned.st_dev == current.st_dev && owned.st_ino == current.st_ino)
            unlinkat(directory, name.constData(), 0);
        close(file);
    }
    if (lock >= 0) close(lock);
    if (directory >= 0) close(directory);
}
}

bool Mcp::Credential::accepts(const QByteArray &authorization) const {
    const auto space = authorization.indexOf(' ');
    if (space != 6 || authorization.left(space).toLower() != "bearer") return false;
    auto start = space + 1;
    while (start < authorization.size() && authorization[start] == ' ') ++start;
    return authorization.size() - start == sizeof token &&
           sodium_memcmp(authorization.constData() + start, token, sizeof token) == 0;
}
