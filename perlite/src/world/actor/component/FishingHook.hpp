#pragma once
#include <cstdint>

namespace perlin::server::actor {
    struct FishingHook {
        bool offhand = false;
        uint64_t hooked = 0;
        int waitTicks = 0, biteTicks = 0;
    };
}
