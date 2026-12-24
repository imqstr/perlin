#include "world/level/structure/kinds/Kinds.hpp"

namespace perlin::server::structure {
    void BuildBuriedTreasure(Start& start) {
        const int x = start.chunkX * 16 + 9, z = start.chunkZ * 16 + 9;
        const int ground = start.world.ground(x, z);
        if (!start.world.BiomeIn(x, ground, z, {"beach", "snowy_beach"})) {
            return;
        }
        Blueprint b("buried_treasure", 3, 3, 3);
        b.Fill(0, 0, 0, 2, 2, 2, "sand");
        b.Chest(1, 1, 1, "north", "chests/buried_treasure");
        start.Add(std::move(b), 0, x - 1, ground - 4, z - 1);
    }
}
