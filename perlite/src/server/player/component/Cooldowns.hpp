#pragma once
#include <cstdint>

namespace perlin::server::player {
    // The ticks from which the items work again.
    struct Cooldowns {
        uint64_t pearl = 0, wind = 0, crossbow = 0;
    };
}
