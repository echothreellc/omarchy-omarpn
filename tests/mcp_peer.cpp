#include "../src/mcp/peer.h"

int main() {
    int pair[2];
    if (socketpair(AF_UNIX, SOCK_STREAM, 0, pair)) return 1;
    const auto owner = geteuid();
    for (int fd : pair) {
        if (!Mcp::sameUser(fd, owner) || Mcp::sameUser(fd, owner + 1)) return 1;
        close(fd);
        if (Mcp::sameUser(fd, owner)) return 1;
    }
}
