#pragma once
#include <cstdint>

namespace perlin::server::actor {
    struct LastAttacker {
        uint64_t player = 0;
        int ticks = 0;
    };
}
