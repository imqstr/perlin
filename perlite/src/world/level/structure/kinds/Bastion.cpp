#include "world/level/structure/kinds/Kinds.hpp"

#include <algorithm>

namespace perlin::server::structure {
    void BuildBastion(Start& start) {
        if (!start.CenterIn({"nether_wastes", "soul_sand_valley", "warped_forest", "crimson_forest"})) {
            return;
        }
        const int y = std::clamp(33 + start.random.NextInt(12), start.world.minY, start.world.maxY - 17);
        Blueprint b("bastion_hall", 27, 17, 21);
        b.Hollow(0, 0, 0, 26, 15, 20, "polished_blackstone_bricks");
        b.Fill(12, 1, 0, 14, 4, 0, "air");
        for (int x = 2; x < 26; x += 6) {
            for (const int z : {2, 18}) {
                b.Fill(x, 1, z, x + 1, 14, z + 1, "blackstone");
            }
        }
        b.Fill(4, 1, 5, 22, 1, 15, "polished_blackstone");
        b.Fill(10, 2, 8, 16, 2, 12, "gold_block");
        b.Chest(3, 2, 4, "south", "chests/bastion_treasure");
        b.Chest(23, 2, 16, "north", "chests/bastion_other");
        for (const int x : {6, 19}) {
            b.Mob(x, 2, 8, "minecraft:piglin_brute");
        }
        start.Add(std::move(b), 0, start.CenterX() - 13, y, start.CenterZ() - 10);
    }
}
