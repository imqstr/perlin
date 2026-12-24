#pragma once
#include <cstdint>

namespace perlin::server::actor {
    struct Courting {
        uint64_t mate = 0;
        int ticks = 0;
    };
}
