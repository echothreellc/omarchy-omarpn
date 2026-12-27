#pragma once

#include <QFile>
#include <fcntl.h>
#include <limits>
#include <sys/stat.h>
#include <unistd.h>

namespace Terminal {
inline bool sameFile(const struct stat &a, const struct stat &b) {
    return a.st_dev == b.st_dev && a.st_ino == b.st_ino && a.st_size == b.st_size
#ifdef Q_OS_LINUX
        && a.st_ctim.tv_nsec == b.st_ctim.tv_nsec
#elif defined(Q_OS_MACOS)
        && a.st_ctimespec.tv_nsec == b.st_ctimespec.tv_nsec
#endif
        && a.st_ctime == b.st_ctime;
}

// For private records and editor returns. Explicit scripts can still use
// stream input. Check the open file and its directory entry before accepting.
inline bool readRegular(int dir, const QByteArray &path, QByteArray &data,
                        qint64 limit = std::numeric_limits<qsizetype>::max()) {
    const int fd = ::openat(dir, path.constData(), O_RDONLY | O_CLOEXEC | O_NOFOLLOW | O_NONBLOCK);
    if (fd < 0) return false;
    QFile file;
    if (!file.open(fd, QIODevice::ReadOnly, QFileDevice::AutoCloseHandle)) {
        ::close(fd);
        return false;
    }
    struct stat before{}, after{};
    if (::fstat(fd, &before) || !S_ISREG(before.st_mode) || before.st_size < 0 || before.st_size > limit)
        return false;
    QByteArray contents;
    while (contents.size() < before.st_size) {
        const auto part = file.read(qMin<qint64>(65536, before.st_size - contents.size()));
        if (part.isEmpty()) return false;
        contents += part;
    }
    if (file.error() != QFileDevice::NoError ||
        ::fstatat(dir, path.constData(), &after, AT_SYMLINK_NOFOLLOW) || !sameFile(before, after))
        return false;
    data = std::move(contents);
    return true;
}
}
