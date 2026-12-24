#include "world/level/structure/kinds/Kinds.hpp"

namespace perlin::server::structure {
    void BuildOceanRuin(Start& start) {
        if (!start.CenterIn({"ocean", "deep_ocean", "cold_ocean", "deep_cold_ocean", "lukewarm_ocean",
                             "deep_lukewarm_ocean", "warm_ocean", "frozen_ocean", "deep_frozen_ocean"})) {
            return;
        }
        Blueprint b("ocean_ruin", 9, 6, 9);
        b.Hollow(0, 0, 0, 8, 4, 8, "stone_bricks", "water");
        for (int x = 1; x < 8; x += 2) {
            b.Fill(x, 3, 0, x, 4, 0, "water");
        }
        b.Chest(2, 1, 2, "south", "chests/underwater_ruin_small");
        const int x = start.CenterX(), z = start.CenterZ();
        start.Add(std::move(b), 0, x - 4, start.world.ground(x, z) - 1, z - 4);
    }
}
