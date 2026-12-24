#pragma once
#include <cstdint>

namespace perlin::movement::vehicle {
    // Counts the ticks under water. Only the surface resets it.
    struct Submersion {
        int32_t ticks = 0;
    };
}
