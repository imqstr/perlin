#include "world/level/structure/kinds/LocalChunk.hpp"

#include <cstdlib>

namespace perlin::server::structure {
    // One desert chunk in a thousand.
    void PlaceDesertWell(LegacyRandom& random, const WorldProbe& probe, ChunkPos pos, ChunkColumn& out) {
        if (random.NextInt(1000) != 0) {
            return;
        }
        constexpr int middle = 8;
        const int x = pos.x * 16 + middle, z = pos.z * 16 + middle;
        const int top = probe.surface(x, z);
        if (!probe.BiomeIn(x, top, z, {"desert"})) {
            return;
        }
        LocalChunk chunk{out, probe.minY, probe.maxY};
        const uint16_t sandstone = DefaultBlock("sandstone"), water = DefaultBlock("water"),
                       slab = DefaultBlock("sandstone_slab");
        for (int dx = -2; dx <= 2; ++dx) {
            for (int dz = -2; dz <= 2; ++dz) {
                chunk.Set(middle + dx, top - 1, middle + dz, sandstone);
                chunk.Set(middle + dx, top - 2, middle + dz, sandstone);
                if (std::abs(dx) == 2 || std::abs(dz) == 2) {
                    chunk.Set(middle + dx, top, middle + dz, sandstone);
                }
            }
        }
        chunk.Set(middle, top - 1, middle, water);
        for (const auto& [dx, dz] : kSides) {
            chunk.Set(middle + dx, top - 1, middle + dz, water);
        }
        for (int dx = -1; dx <= 1; ++dx) {
            for (int dz = -1; dz <= 1; ++dz) {
                if (dx != 0 && dz != 0) {
                    for (int h = 0; h < 3; ++h) {
                        chunk.Set(middle + dx, top + h, middle + dz, sandstone);
                    }
                }
                chunk.Set(middle + dx, top + 3, middle + dz, dx == 0 && dz == 0 ? sandstone : slab);
            }
        }
    }
}
