#include "world/level/structure/kinds/Kinds.hpp"

namespace perlin::server::structure {
    void BuildMonument(Start& start) {
        LegacyRandom& r = start.random;
        const int x = start.CenterX() - 29, z = start.CenterZ() - 29;
        if (!start.world.BiomeIn(
                x + 29, 50, z + 29,
                {"deep_ocean", "deep_cold_ocean", "deep_lukewarm_ocean", "deep_frozen_ocean"}))
            return;
        Blueprint b("monument", 58, 23, 58);
        const auto prism = [&] {
            const float f = r.NextFloat();
            return f < 0.5f ? "prismarine_bricks" : f < 0.8f ? "prismarine" : "dark_prismarine";
        };
        // Base slab, outer walls with the two front towers and wings, the roof, water inside.
        b.Fill(0, 0, 0, 57, 22, 57, "water");
        for (int xx = 0; xx < 58; xx++)
            for (int zz = 0; zz < 58; zz++)
                b.Set(xx, 0, zz, prism());
        for (int yy = 1; yy <= 12; yy++)
            for (int i = 0; i < 58; i++)
                for (const int w : {0, 57}) {
                    b.Set(i, yy, w, prism());
                    b.Set(w, yy, i, prism());
                }
        b.Fill(23, 1, 0, 34, 9, 0, "water"); // the entrance
        for (int k = 0; k < 10; k++)
            b.Fill(k + 1, 13 + k / 2, k + 1, 56 - k, 13 + k / 2, 56 - k, prism());
        b.Fill(10, 13, 10, 47, 17, 47, "water");
        // Inner rooms and pillars with sea lanterns.
        for (int px = 8; px < 50; px += 10)
            for (int pz = 8; pz < 50; pz += 10) {
                b.Fill(px, 1, pz, px + 1, 12, pz + 1, prism());
                b.Set(px, 6, pz, "sea_lantern");
            }
        b.Fill(24, 1, 24, 33, 8, 33, "prismarine_bricks");
        b.Fill(25, 2, 25, 32, 7, 32, "water");
        // The treasure: eight gold blocks in the core, wrapped in dark prismarine.
        b.Fill(27, 3, 27, 30, 6, 30, "dark_prismarine");
        b.Fill(28, 4, 28, 29, 5, 29, "gold_block");
        // Sponge rooms.
        b.Fill(5, 15, 5, 9, 18, 9, "wet_sponge");
        b.Fill(6, 16, 6, 8, 17, 8, "water");
        // Three elder guardians (the core, both wings) and the guardians.
        b.Mob(28, 9, 28, "minecraft:elder_guardian");
        b.Mob(5, 3, 50, "minecraft:elder_guardian");
        b.Mob(50, 3, 50, "minecraft:elder_guardian");
        for (int i = 0; i < 6; i++) {
            const int gz = 10 + r.NextInt(38), gy = 2 + r.NextInt(10), gx = 10 + r.NextInt(38);
            b.Mob(gx, gy, gz, "minecraft:guardian");
        }
        start.Add(std::move(b), 0, x, 39, z);
    }
}
