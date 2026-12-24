#pragma once
#include <cstdint>

namespace perlin::server::actor {
    struct StatusEffect {
        int amplifier = 0, ticks = 0;
        uint64_t shooter = 0;
    };
}
