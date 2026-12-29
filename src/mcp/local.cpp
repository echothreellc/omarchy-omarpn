#include "budgets.h"
#include "local.h"
#include "peer.h"
#include "channel.h"
#include "runtime.h"

#include <fcntl.h>
#include <poll.h>
#include <sys/socket.h>
#include <sys/un.h>
#include <unistd.h>

namespace Mcp {
namespace {
int streamSocket(int listener = -1) {
#ifdef __APPLE__
    const int fd = listener < 0 ? socket(AF_UNIX, SOCK_STREAM, 0) : accept(listener, nullptr, nullptr);
    if (fd >= 0 && (fcntl(fd, F_SETFD, FD_CLOEXEC) || fcntl(fd, F_SETFL, O_NONBLOCK))) {
        close(fd);
        return -1;
    }
    return fd;
#else
    constexpr int flags = SOCK_NONBLOCK | SOCK_CLOEXEC;
    return listener < 0 ? socket(AF_UNIX, SOCK_STREAM | flags, 0)
                        : accept4(listener, nullptr, nullptr, flags);
#endif
}

template<class Operation>
int endpoint(int fd, int directory, const QByteArray &file, Operation operation) {
    sockaddr_un addr{};
    addr.sun_family = AF_UNIX;
#ifdef __APPLE__
    // Only used during startup, before creating any worker threads.
    addr.sun_len = sizeof addr;
    if (file.size() >= qsizetype(sizeof addr.sun_path)) return -1;
    memcpy(addr.sun_path, file.constData(), file.size());
    const int previous = open(".", O_RDONLY | O_DIRECTORY | O_CLOEXEC);
    if (previous < 0) return -1;
    if (fchdir(directory)) {
        close(previous);
        return -1;
    }
#else
    // Keep resolution anchored even if an ancestor is renamed.
    snprintf(addr.sun_path, sizeof addr.sun_path, "/proc/self/fd/%d/%s", directory, file.constData());
#endif
    const int result = operation(fd, reinterpret_cast<const sockaddr *>(&addr), sizeof addr);
#ifdef __APPLE__
    const int restored = fchdir(previous);
    close(previous);
    if (restored) return -1;
#endif
    return result;
}

bool privateSocket(int directory, const QByteArray &file, struct stat &info) {
    return fstatat(directory, file, &info, AT_SYMLINK_NOFOLLOW) == 0 &&
           info.st_uid == geteuid() && info.st_nlink == 1 &&
           (info.st_mode & (S_IFMT | 07777)) == (S_IFSOCK | 0600);
}

// Only forward complete frames. Stop reading a direction while its sink
// is blocked, without blocking traffic in the opposite direction.
struct Relay {
    QByteArray partial{}, ready{};
    bool eof = false;
    int limit;
    explicit Relay(int limit) : limit(limit) {}

    bool readFrom(int source) {
        char bytes[4096];
        const auto n = read(source, bytes, sizeof bytes);
        if (n < 0) return errno == EAGAIN || errno == EINTR;
        if (!n) {
            eof = true;
            return partial.isEmpty();
        }
        for (int i = 0; i < n; ++i) {
            if (bytes[i] == '\n') {
                ready += partial + '\n';
                partial.clear();
            } else {
                if (partial.size() >= limit) return false;
                partial += bytes[i];
            }
        }
        return true;
    }

    bool writeTo(int sink) {
        const auto n = write(sink, ready.constData(), ready.size());
        if (n < 0) return errno == EAGAIN || errno == EINTR;
        ready.remove(0, n);
        return n > 0;
    }
};

int forward(int fd) {
    Relay requests(requestBytes), replies(responseBytes);
    if (!isatty(STDOUT_FILENO) &&
        fcntl(STDOUT_FILENO, F_SETFL, fcntl(STDOUT_FILENO, F_GETFL) | O_NONBLOCK)) return 1;
    for (;;) {
        pollfd fds[] = {{!requests.eof && requests.ready.isEmpty() ? STDIN_FILENO : -1, POLLIN, 0},
                        {fd, 0, 0}, {replies.ready.isEmpty() ? -1 : STDOUT_FILENO, POLLOUT, 0}};
        if (replies.ready.isEmpty()) fds[1].events |= POLLIN;
        if (!requests.ready.isEmpty()) fds[1].events |= POLLOUT;
        if (!fds[1].events) fds[1].fd = -1;
        if (poll(fds, 3, -1) < 0) {
            if (errno == EINTR) continue;
            return 1;
        }
        for (auto &item : fds)
            if (item.revents & (POLLERR | POLLNVAL)) return 1;
        if (fds[0].revents) {
            if (!requests.readFrom(STDIN_FILENO)) return 1;
            if (requests.eof && shutdown(fd, SHUT_WR)) return 1;
        }
        if (fds[1].revents & POLLOUT && !requests.writeTo(fd)) return 1;
        if (fds[1].revents & (POLLIN | POLLHUP)) {
            if (!replies.readFrom(fd)) return 1;
            if (replies.eof) return requests.ready.isEmpty() && replies.ready.isEmpty() ? 0 : 1;
        }
        if (fds[2].revents && !replies.writeTo(STDOUT_FILENO)) return 1;
    }
}
}

bool Local::listen(const QByteArray &name, Channels &channels) {
    directory = runtimeDirectory(true);
    if (directory < 0) return false;
    file = name + ".sock";
    fd = streamSocket();
    if (fd < 0) return false;
    const auto previous = umask(0177);
    const auto bound = endpoint(fd, directory, file, ::bind);
    umask(previous);
    if (bound || !privateSocket(directory, file, created) || ::listen(fd, 32)) return false;
    notifier = std::make_unique<QSocketNotifier>(fd, QSocketNotifier::Read);
    QObject::connect(notifier.get(), &QSocketNotifier::activated, &channels, [this, &channels] {
        const int peer = streamSocket(fd);
        if (peer < 0) return;
        if (channels.children().size() >= 32 || !sameUser(peer, geteuid())) close(peer);
        else channels.attach(peer, peer);
    });
    return true;
}

Local::~Local() {
    notifier.reset();
    struct stat current{};
    if (S_ISSOCK(created.st_mode) && privateSocket(directory, file, current) &&
        current.st_dev == created.st_dev && current.st_ino == created.st_ino)
        unlinkat(directory, file, 0);
    if (fd >= 0) close(fd);
    if (directory >= 0) close(directory);
}

int adapt(const QByteArray &name) {
    const int directory = runtimeDirectory(false);
    if (directory < 0) return 1;
    const auto file = name + ".sock";
    struct stat info{};
    const int fd = streamSocket();
    const bool connected = fd >= 0 && privateSocket(directory, file, info) &&
        endpoint(fd, directory, file, ::connect) == 0 && sameUser(fd, geteuid());
    close(directory);
    const int result = connected ? forward(fd) : 1;
    if (fd >= 0) close(fd);
    return result;
}
}
