#include "util/BrokenPipe.hpp"

#include <cerrno>
#include <cstdio>
#include <sys/socket.h>
#include <unistd.h>

int main() {
    // The test runner may already ignore SIGPIPE.
    std::signal(SIGPIPE, SIG_DFL);
    perlin::IgnoreBrokenPipeSignal();

    int sockets[2];
    if (socketpair(AF_UNIX, SOCK_STREAM, 0, sockets) != 0)
        return 1;
    close(sockets[1]);
    const auto sent = write(sockets[0], "x", 1);
    const int error = errno;
    close(sockets[0]);
    if (sent != -1 || error != EPIPE) {
        std::fprintf(stderr, "Expected EPIPE after peer disconnect, got %zd (errno %d)\n", sent, error);
        return 1;
    }
    return 0;
}
