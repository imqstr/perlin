#include "world/level/structure/kinds/Kinds.hpp"

namespace perlin::server::structure {
    void BuildPillagerOutpost(Start& start) {
        if (!start.CenterIn({"desert", "plains", "savanna", "snowy_plains", "taiga", "meadow", "frozen_peaks",
                             "jagged_peaks", "stony_peaks", "snowy_slopes", "grove", "cherry_grove"})) {
            return;
        }
        Blueprint b("watchtower", 9, 19, 9);
        b.Hollow(1, 0, 1, 7, 17, 7, "dark_oak_planks");
        for (int y = 4; y < 17; y += 4) {
            b.Fill(1, y, 1, 7, y, 7, "dark_oak_planks");
            b.Set(3, y, 3, "air");
        }
        for (int y = 1; y < 17; ++y) {
            b.Set(3, y, 3, "ladder[facing_direction=2]");
        }
        b.Fill(4, 1, 1, 4, 2, 1, "air");
        b.Fill(0, 18, 0, 8, 18, 8, "dark_oak_planks");
        b.Chest(5, 17, 5, "south", "chests/pillager_outpost");
        b.Mob(4, 17, 4, "minecraft:pillager");
        const int x = start.CenterX(), z = start.CenterZ();
        start.Add(std::move(b), 0, x - 4, start.world.ground(x, z) - 1, z - 4);
    }
}
