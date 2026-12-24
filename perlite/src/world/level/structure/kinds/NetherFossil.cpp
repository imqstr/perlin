#include "world/level/structure/kinds/Kinds.hpp"

namespace perlin::server::structure {
    void BuildNetherFossil(Start& start) {
        if (!start.CenterIn({"soul_sand_valley"})) {
            return;
        }
        Blueprint b("nether_fossil", 11, 6, 7);
        b.Fill(1, 1, 3, 9, 1, 3, "bone_block[pillar_axis=x]");
        for (int x = 1; x < 10; x += 2) {
            b.Fill(x, 1, 1, x, 1, 5, "bone_block[pillar_axis=z]");
            b.Fill(x, 1, 1, x, 4, 1, "bone_block");
            b.Fill(x, 1, 5, x, 4, 5, "bone_block");
        }
        const int x = start.CenterX(), z = start.CenterZ();
        start.Add(std::move(b), 0, x - 5, start.world.ground(x, z), z - 3);
    }
}
