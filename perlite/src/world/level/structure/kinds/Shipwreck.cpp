#include "world/level/structure/kinds/Kinds.hpp"

namespace perlin::server::structure {
    void BuildShipwreck(Start& start) {
        if (!start.CenterIn({"ocean", "deep_ocean", "cold_ocean", "deep_cold_ocean", "lukewarm_ocean",
                             "deep_lukewarm_ocean", "warm_ocean", "frozen_ocean", "deep_frozen_ocean",
                             "beach", "snowy_beach"})) {
            return;
        }
        Blueprint b("shipwreck", 7, 8, 19);
        b.Hollow(1, 0, 1, 5, 4, 17, "oak_planks");
        b.Fill(2, 4, 5, 4, 4, 13, "air");
        b.Fill(3, 4, 8, 3, 7, 8, "oak_log");
        b.Chest(2, 1, 3, "south", "chests/shipwreck_supply");
        b.Chest(4, 1, 15, "north", "chests/shipwreck_treasure");
        const int x = start.CenterX(), z = start.CenterZ();
        start.Add(std::move(b), 0, x - 3, start.world.ground(x, z) - 2, z - 9);
    }
}
