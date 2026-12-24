#include "world/level/structure/kinds/Kinds.hpp"

#include <algorithm>
#include <cstdlib>

namespace perlin::server::structure {
    void BuildDesertPyramid(Start& start) {
        const int x = start.chunkX * 16, z = start.chunkZ * 16;
        const auto& surface = start.world.surface;
        const int ground = surface(x + 10, z + 10);
        if (!start.world.BiomeIn(x + 10, ground, z + 10, {"desert"})) {
            return;
        }
        Blueprint b("desert_pyramid", 21, 27, 21);
        const int g = 12; // the ground floor
        int lowest = ground;
        for (int dx = 0; dx <= 20; dx += 4) {
            for (int dz = 0; dz <= 20; dz += 4) {
                lowest = std::min(lowest, surface(x + dx, z + dz));
            }
        }
        const int floorY = lowest - start.random.NextInt(3);
        b.Fill(0, g - 4, 0, 20, g - 1, 20, "sandstone");
        // The hidden chamber: four chests, and TNT under the pressure plate.
        b.Fill(7, 0, 7, 13, g - 1, 13, "sandstone");
        b.Fill(8, 2, 8, 12, 5, 12, "air");
        b.Fill(9, 1, 9, 11, 1, 11, "tnt");
        b.Set(10, 2, 10, "stone_pressure_plate");
        b.Chest(10, 2, 8, "south", "chests/desert_pyramid");
        b.Chest(10, 2, 12, "north", "chests/desert_pyramid");
        b.Chest(8, 2, 10, "east", "chests/desert_pyramid");
        b.Chest(12, 2, 10, "west", "chests/desert_pyramid");
        for (const int c : {8, 12}) {
            b.Fill(c, 2, c, c, 5, c, "cut_sandstone");
        }
        b.Fill(10, 6, 10, 10, g - 1, 10, "air");
        // The pyramid: stepped layers, hollow inside.
        for (int k = 0; k <= 9; ++k) {
            const int y = g + k;
            b.Fill(k, y, k, 20 - k, y, 20 - k, "sandstone");
            if (k < 8) {
                b.Fill(k + 1, y, k + 1, 19 - k, y, 19 - k, k == 0 ? "sandstone" : "air");
            }
        }
        b.Fill(1, g, 1, 19, g, 19, "sandstone");
        for (int dx = -2; dx <= 2; ++dx) {
            for (int dz = -2; dz <= 2; ++dz) {
                if (std::abs(dx) == 2 || std::abs(dz) == 2 || (dx == 0) != (dz == 0)) {
                    b.Set(10 + dx, g, 10 + dz, "orange_terracotta");
                }
            }
        }
        b.Set(10, g, 10, "blue_terracotta");
        // The two front towers and the entrance between them.
        for (const int tx : {0, 16}) {
            b.Hollow(tx, g, 0, tx + 4, g + 9, 4, "sandstone");
            for (int y = g + 2; y <= g + 8; y += 3) {
                b.Fill(tx, y, 0, tx + 4, y, 0, "orange_terracotta");
            }
            b.Fill(tx + 1, g + 10, 1, tx + 3, g + 10, 3, "cut_sandstone");
            b.Fill(tx + 2, g + 1, 4, tx + 2, g + 3, 4, "air");
        }
        b.Fill(8, g + 1, 0, 12, g + 4, 0, "sandstone");
        b.Fill(9, g + 1, 0, 11, g + 3, 1, "air");
        b.Fill(9, g + 5, 0, 11, g + 5, 0, "chiseled_sandstone");
        const int turns = start.random.NextInt(4);
        const auto [ox, oz] = Turned(turns, 10, 10);
        start.Add(std::move(b), turns, x + 10 - ox, floorY - g, z + 10 - oz);
        if (!start.pieces.empty()) {
            start.pieces.back().sandstoneFrom = floorY - 5;
        }
    }
}
