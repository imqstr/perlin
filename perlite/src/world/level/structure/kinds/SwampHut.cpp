#include "world/level/structure/kinds/Kinds.hpp"

namespace perlin::server::structure {
    void BuildSwampHut(Start& start) {
        const int x = start.chunkX * 16, z = start.chunkZ * 16;
        const int ground = start.world.surface(x + 3, z + 4);
        if (!start.world.BiomeIn(x + 3, ground, z + 4, {"swamp"})) {
            return;
        }
        Blueprint b("swamp_hut", 7, 12, 9);
        const int f = 5; // the floor
        for (const int px : {1, 5}) {
            for (const int pz : {2, 7}) {
                b.Fill(px, 0, pz, px, f + 3, pz, "oak_log");
            }
        }
        b.Fill(1, f, 1, 5, f, 7, "spruce_planks");
        b.Fill(1, f + 1, 2, 5, f + 3, 7, "spruce_planks");
        b.Fill(2, f + 1, 3, 4, f + 3, 6, "air");
        b.Fill(3, f + 1, 2, 3, f + 2, 2, "air");
        b.Set(1, f + 2, 4, "air");
        b.Set(5, f + 2, 4, "air");
        b.Fill(1, f + 1, 1, 5, f + 1, 1, "oak_fence");
        b.Fill(0, f + 4, 1, 6, f + 4, 8, "spruce_planks");
        b.Fill(0, f + 4, 0, 6, f + 4, 0, "spruce_stairs[weirdo_direction=2]");
        b.Fill(0, f + 4, 8, 6, f + 4, 8, "spruce_stairs[weirdo_direction=3]");
        b.Set(4, f + 1, 6, "cauldron");
        b.Set(2, f + 1, 6, "crafting_table");
        b.Set(2, f + 2, 3, "flower_pot");
        b.Mob(3, f + 1, 4, "minecraft:witch");
        b.Mob(3, f + 1, 5, "minecraft:cat");
        start.Add(std::move(b), start.random.NextInt(4), x, ground - f, z);
    }
}
