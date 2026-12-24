#include "world/level/structure/kinds/LocalChunk.hpp"

#include <cmath>

namespace perlin::server::structure {
    // One chunk in 24, deep down.
    void PlaceGeode(LegacyRandom& random, const WorldProbe& probe, ChunkPos, ChunkColumn& out) {
        if (random.NextInt(24) != 0) {
            return;
        }
        LocalChunk chunk{out, probe.minY, probe.maxY};
        const int y = probe.minY + 6 + random.NextInt(80);
        const double radius = 3.5 + random.NextDouble() * 1.5;
        if (!chunk.Solid(8, y, 8)) {
            return;
        }
        const uint16_t basalt = DefaultBlock("smooth_basalt"), calcite = DefaultBlock("calcite"),
                       amethyst = DefaultBlock("amethyst_block"), budding = DefaultBlock("budding_amethyst");
        for (int dx = -6; dx <= 6; ++dx) {
            for (int dy = -6; dy <= 6; ++dy) {
                for (int dz = -6; dz <= 6; ++dz) {
                    const double d = std::sqrt(static_cast<double>(dx * dx + dy * dy + dz * dz));
                    if (d > radius + 2.0) {
                        continue;
                    }
                    uint16_t block = BlockRegistry::kAir;
                    if (d > radius + 1.0) {
                        block = basalt;
                    } else if (d > radius) {
                        block = calcite;
                    } else if (d > radius - 1.0) {
                        block = random.NextFloat() < 0.083f ? budding : amethyst;
                    }
                    chunk.Set(8 + dx, y + dy, 8 + dz, block);
                }
            }
        }
    }
}
