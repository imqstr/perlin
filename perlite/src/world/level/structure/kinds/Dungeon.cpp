#include "world/level/structure/kinds/LocalChunk.hpp"

#include <cstdlib>

namespace perlin::server::structure {
    // A cobblestone room where a cave leaves one to five openings at its floor.
    void PlaceDungeon(LegacyRandom& random, const WorldProbe& probe, ChunkPos pos, ChunkColumn& out) {
        LocalChunk chunk{out, probe.minY, probe.maxY};
        const uint16_t air = BlockRegistry::kAir, cobble = DefaultBlock("cobblestone"),
                       mossy = DefaultBlock("mossy_cobblestone");
        for (int attempt = 0; attempt < 8; ++attempt) {
            const int cx = 4 + random.NextInt(8), cz = 4 + random.NextInt(8),
                      cy = probe.minY + 6 + random.NextInt(100);
            const int xr = random.NextInt(2) + 2, zr = random.NextInt(2) + 2;
            const auto isWall = [&](int dx, int dz) {
                return std::abs(dx) == xr + 1 || std::abs(dz) == zr + 1;
            };
            const auto openings = [&]() -> int {
                int count = 0;
                for (int dx = -xr - 1; dx <= xr + 1; ++dx) {
                    for (int dz = -zr - 1; dz <= zr + 1; ++dz) {
                        if (!chunk.Solid(cx + dx, cy - 1, cz + dz) ||
                            !chunk.Solid(cx + dx, cy + 4, cz + dz)) {
                            return 0;
                        }
                        count += isWall(dx, dz) && chunk.Get(cx + dx, cy, cz + dz) == air &&
                                 chunk.Get(cx + dx, cy + 1, cz + dz) == air;
                    }
                }
                return count;
            }();
            if (openings < 1 || openings > 5) {
                continue;
            }
            for (int dx = -xr - 1; dx <= xr + 1; ++dx) {
                for (int dz = -zr - 1; dz <= zr + 1; ++dz) {
                    for (int dy = 3; dy >= -1; --dy) {
                        if (!isWall(dx, dz) && dy != -1) {
                            chunk.Set(cx + dx, cy + dy, cz + dz, air);
                        } else if (chunk.Solid(cx + dx, cy + dy, cz + dz)) {
                            chunk.Set(cx + dx, cy + dy, cz + dz,
                                      dy == -1 && random.NextInt(4) != 0 ? mossy : cobble);
                        }
                    }
                }
            }
            for (int chest = 0; chest < 2; ++chest) {
                for (int attempts = 0; attempts < 3; ++attempts) {
                    const int x = cx + random.NextInt(xr * 2 + 1) - xr,
                              z = cz + random.NextInt(zr * 2 + 1) - zr;
                    int walls = 0;
                    for (const auto& [dx, dz] : kSides) {
                        walls += chunk.Solid(x + dx, cy, z + dz);
                    }
                    if (walls == 1 && chunk.Get(x, cy, z) == air) {
                        chunk.Set(x, cy, z, DefaultBlock("chest"));
                        out.generated.push_back({GeneratedExtra::Loot, pos.x * 16 + x, cy, pos.z * 16 + z,
                                                 "chests/simple_dungeon"});
                        break;
                    }
                }
            }
            chunk.Set(cx, cy, cz, DefaultBlock("mob_spawner"));
            return;
        }
    }
}
