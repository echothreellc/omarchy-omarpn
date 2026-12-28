#include "credential.h"

#include "runtime.h"
#include <fcntl.h>
#include <sodium.h>
#include <sys/file.h>
#include <sys/stat.h>
#include <unistd.h>

namespace Mcp {
bool Credential::create(unsigned port) {
    directory = runtimeDirectory(true);
    if (directory < 0) return false;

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
#ifdef __APPLE__
    const auto temporary = base + "." + QByteArray::number(randombytes_random()) + ".tmp";
    file = openat(directory, temporary, O_CREAT | O_EXCL | O_WRONLY | O_CLOEXEC, 0600);
    if (file < 0) return false;
    if (write(file, token, sizeof token) == sizeof token &&
        renameatx_np(directory, temporary, directory, name, RENAME_EXCL) == 0)
        return privateNode(file, S_IFREG | 0600);
    unlinkat(directory, temporary, 0);
    return false;
#else
    file = openat(directory, ".", O_TMPFILE | O_WRONLY | O_CLOEXEC, 0600);
    return file >= 0 && write(file, token, sizeof token) == sizeof token &&
           linkat(file, "", directory, name.constData(), AT_EMPTY_PATH) == 0 &&
           privateNode(file, S_IFREG | 0600);
#endif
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
