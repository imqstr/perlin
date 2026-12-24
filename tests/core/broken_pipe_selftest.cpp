#include "util/BrokenPipe.hpp"

#include <gtest/gtest.h>
#include <cerrno>
#include <sys/socket.h>
#include <unistd.h>

TEST(BrokenPipe, IsAnErrorNotASignal) {
    // The test runner may already ignore SIGPIPE.
    std::signal(SIGPIPE, SIG_DFL);
    perlin::IgnoreBrokenPipeSignal();

    int sockets[2];
    EXPECT_EQ(socketpair(AF_UNIX, SOCK_STREAM, 0, sockets), 0);
    close(sockets[1]);
    const auto sent = write(sockets[0], "x", 1);
    const int error = errno;
    close(sockets[0]);
    EXPECT_EQ(sent, -1) << "Expected EPIPE after peer disconnect, got " << sent << " (errno " << error << ")";
    EXPECT_EQ(error, EPIPE) << "Expected EPIPE after peer disconnect, got " << sent;
}
