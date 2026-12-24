#include "world/level/structure/kinds/Kinds.hpp"

namespace perlin::server::structure {
    void BuildMansion(Start& start) {
        LegacyRandom& r = start.random;
        const int x = start.chunkX * 16 + 7, z = start.chunkZ * 16 + 7;
        const int ground = start.world.surface(x + 15, z + 15);
        if (!start.world.BiomeIn(x + 15, ground, z + 15, {"dark_forest", "pale_garden"}))
            return;
        // Two storeys of dark oak and cobblestone with rooms off a central hall, a roof, chests,
        // vindicators and evokers.
        const int W = 31, D = 31, H = 18;
        Blueprint b("mansion", W, H, D);
        b.Fill(0, 0, 0, W - 1, 0, D - 1, "cobblestone");
        for (int floor = 0; floor < 2; floor++) {
            const int y0 = 1 + floor * 6;
            b.Hollow(0, y0 - 1, 0, W - 1, y0 + 5, D - 1, "dark_oak_planks", "air");
            for (int i = 0; i < W; i += 5) {
                b.Fill(i, y0, 0, i, y0 + 4, 0, "dark_oak_log");
                b.Fill(i, y0, D - 1, i, y0 + 4, D - 1, "dark_oak_log");
                b.Fill(0, y0, i, 0, y0 + 4, i, "dark_oak_log");
                b.Fill(W - 1, y0, i, W - 1, y0 + 4, i, "dark_oak_log");
                if (i + 2 < W) {
                    b.Set(i + 2, y0 + 2, 0, "glass_pane");
                    b.Set(i + 2, y0 + 2, D - 1, "glass_pane");
                }
            }
            // Rooms: walls every ten blocks with doorways, carpets, a chest in some.
            for (int w = 10; w < W - 1; w += 10) {
                b.Fill(w, y0, 1, w, y0 + 4, D - 2, "birch_planks");
                b.Fill(1, y0, w, W - 2, y0 + 4, w, "birch_planks");
                for (int k = 5; k < W - 1; k += 10) {
                    b.Fill(w, y0, k, w, y0 + 2, k, "air");
                    b.Fill(k, y0, w, k, y0 + 2, w, "air");
                }
            }
            for (int rx = 0; rx < 3; rx++)
                for (int rz = 0; rz < 3; rz++) {
                    const int ox = 1 + rx * 10, oz = 1 + rz * 10;
                    static constexpr std::string_view carpets[] = {"red_carpet", "white_carpet",
                                                                   "brown_carpet"};
                    const std::string_view carpet = carpets[r.NextInt(3)];
                    b.Fill(ox + 1, y0, oz + 1, ox + 7, y0, oz + 7, carpet);
                    if (r.NextInt(3) == 0)
                        b.Chest(ox + 1, y0, oz + 1, "south", "chests/woodland_mansion");
                    if (r.NextInt(2) == 0)
                        b.Mob(ox + 4, y0, oz + 4,
                              r.NextInt(3) == 0 ? "minecraft:evocation_illager" : "minecraft:vindicator");
                }
        }
        b.Fill(14, 1, 0, 16, 3, 0, "air"); // the front door
        b.Fill(14, 0, 0, 16, 0, 0, "stone_stairs[weirdo_direction=2]");
        for (int k = 0; k < 5; k++)
            b.Fill(k, 13 + k, k, W - 1 - k, 13 + k, D - 1 - k, "dark_oak_planks");
        b.Fill(5, 17, 5, W - 6, 17, D - 6, "dark_oak_slab");
        start.Add(std::move(b), r.NextInt(4), x, ground, z);
    }
}
