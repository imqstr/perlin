#pragma once
#include <cstdint>

namespace perlin::server::actor {
    struct Target {
        uint64_t player = 0;
        int unseenTicks = 0;
        bool provoked = false;
    };
}
