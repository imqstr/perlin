#pragma once
#include <cstdint>

namespace perlin::movement {
    // The number of the tick in the movement packets.
    struct InputTick {
        uint64_t value = 0;
    };
}
