#include "world/level/structure/kinds/Kinds.hpp"

namespace perlin::server::structure {
    void BuildJunglePyramid(Start& start) {
        const int x = start.chunkX * 16, z = start.chunkZ * 16;
        const int ground = start.world.surface(x + 6, z + 7);
        if (!start.world.BiomeIn(x + 6, ground, z + 7, {"jungle", "bamboo_jungle"})) {
            return;
        }
        Blueprint b("jungle_pyramid", 12, 14, 15);
        const auto stone = [&] {
            return start.random.NextFloat() < 0.4f ? "mossy_cobblestone" : "cobblestone";
        };
        const auto box = [&](int x0, int y0, int z0, int x1, int y1, int z1, bool hollow) {
            for (int bx = x0; bx <= x1; ++bx) {
                for (int by = y0; by <= y1; ++by) {
                    for (int bz = z0; bz <= z1; ++bz) {
                        const bool edge =
                            bx == x0 || bx == x1 || by == y0 || by == y1 || bz == z0 || bz == z1;
                        b.Set(bx, by, bz, !hollow || edge ? stone() : "air");
                    }
                }
            }
        };
        box(0, 0, 0, 11, 4, 14, true);   // the lower floor, half underground
        box(1, 4, 1, 10, 8, 13, true);   // the main hall
        box(2, 8, 2, 9, 11, 12, true);   // the upper storey
        box(3, 11, 4, 8, 13, 10, false); // the roof
        b.Fill(5, 5, 1, 6, 7, 1, "air");
        b.Fill(5, 4, 0, 6, 4, 0, "stone_stairs[weirdo_direction=2]");
        for (int y = 1; y <= 3; ++y) {
            b.Fill(5, y, 10 - y, 6, y, 10 - y, "stone_stairs[weirdo_direction=3]");
        }
        b.Fill(5, 4, 7, 6, 4, 9, "air");
        // The arrow trap across the lower corridor.
        b.Set(1, 1, 4, "tripwire_hook");
        b.Fill(2, 1, 4, 9, 1, 4, "trip_wire");
        b.Set(10, 1, 4, "tripwire_hook");
        b.Set(10, 2, 6, "dispenser[facing_direction=4]");
        b.Chest(2, 1, 12, "east", "chests/jungle_temple");
        // The levers of the second chest.
        b.Fill(7, 2, 13, 9, 2, 13, "lever[lever_direction=north]");
        b.Chest(9, 1, 11, "west", "chests/jungle_temple");
        b.Set(7, 1, 11, "sticky_piston[facing_direction=1]");
        start.Add(std::move(b), start.random.NextInt(4), x, ground - 4, z);
    }
}
