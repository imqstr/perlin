#pragma once

#include <csignal>

namespace perlin {
    // TLS and other socket writers can write after the peer disconnects. Let
    // them handle EPIPE instead of terminating the process on SIGPIPE.
    inline void IgnoreBrokenPipeSignal() {
#if defined(SIGPIPE) && !defined(__EMSCRIPTEN__)
        std::signal(SIGPIPE, SIG_IGN);
#endif
    }
}
