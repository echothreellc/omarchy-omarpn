#pragma once
#include <sys/socket.h>
#include <unistd.h>

namespace Mcp {
inline bool sameUser(int fd, uid_t expected) {
#ifdef __APPLE__
    uid_t user;
    gid_t group;
    return getpeereid(fd, &user, &group) == 0 && user == expected;
#else
    ucred peer{};
    socklen_t length = sizeof peer;
    return getsockopt(fd, SOL_SOCKET, SO_PEERCRED, &peer, &length) == 0 &&
           length == sizeof peer && peer.uid == expected;
#endif
}
}
