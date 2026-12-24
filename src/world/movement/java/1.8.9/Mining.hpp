#pragma once
#include "util/Java189BlockRules.hpp"
#include "world/movement/java/LegacyIds.hpp"

namespace perlin::physics::java189 {
    inline bool EyeInWater(uint16_t raw, double relativeY) {
        const int id = BlockId(raw), meta = Meta(raw);
        const bool water = id == block::Water || id == block::FlowingWater;
        return water && relativeY < 1.0 - (meta >= 8 ? 0 : meta) / 9.0;
    }
    constexpr double BlockReach(bool creative) {
        return creative ? 5.0 : 4.5;
    }
    constexpr double EntityReach(bool creative) {
        return creative ? 6.0 : 3.0;
    }
}
