#include "world/level/structure/kinds/Kinds.hpp"

namespace perlin::server::structure {
    void BuildAncientCity(Start& start) {
        constexpr int floor = -45;
        const int x = start.CenterX(), z = start.CenterZ();
        if (!start.world.BiomeIn(x, floor, z, {"deep_dark"})) {
            return;
        }
        Blueprint b("ancient_city", 29, 10, 29);
        b.Fill(0, 0, 0, 28, 0, 28, "deepslate_bricks");
        b.Fill(12, 1, 12, 16, 1, 16, "reinforced_deepslate");
        for (int px = 2; px < 28; px += 8) {
            for (int pz = 2; pz < 28; pz += 8) {
                b.Fill(px, 1, pz, px + 1, 6, pz + 1, "deepslate_tiles");
                b.Set(px, 1, pz + 2, "sculk");
            }
        }
        b.Chest(3, 1, 3, "south", "chests/ancient_city");
        b.Chest(25, 1, 25, "north", "chests/ancient_city");
        start.Add(std::move(b), 0, x - 14, floor, z - 14);
    }
}
