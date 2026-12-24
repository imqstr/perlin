#pragma once
#include <cstdint>
#include <glm/glm.hpp>

namespace perlin::interaction {
    struct BreakingBlock {
        // Rounding must not cost a block that is due an extra tick.
        static constexpr float kBroken = 0.99999f;

        glm::ivec3 cell{};
        int face = 1;
        uint16_t block = 0;
        float progress = 0.0f;
        int hits = 0;
    };
}
