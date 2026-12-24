#pragma once

#include "world/level/chunk/ChunkManager.hpp"

#include <cmath>

namespace perlin::server {
    inline void PreloadJoinTerrain(ChunkManager& world, double x, double z) {
        constexpr double worldLimit = 30'000'000.0;
        if (!std::isfinite(x) || !std::isfinite(z) || std::abs(x) > worldLimit || std::abs(z) > worldLimit)
            return;
        const ChunkPos center{static_cast<int>(std::floor(x / 16.0)), static_cast<int>(std::floor(z / 16.0))};
        world.Request(center, true);
        for (int dx = -1; dx <= 1; ++dx)
            for (int dz = -1; dz <= 1; ++dz)
                if (dx != 0 || dz != 0)
                    world.Request({center.x + dx, center.z + dz}, true);
    }
}
