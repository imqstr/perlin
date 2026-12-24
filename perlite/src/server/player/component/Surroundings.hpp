#pragma once
#include <cstdint>

namespace perlin::server::player {
    // The blocks that touch the player in this tick, as BlockTouch flags.
    struct Surroundings {
        uint32_t feet = 0, body = 0, eyes = 0, below = 0;
        bool rainedOn = false;
        bool underWorld = false;

        bool Touches(uint32_t touch) const {
            return ((feet | body) & touch) != 0;
        }
    };
}
