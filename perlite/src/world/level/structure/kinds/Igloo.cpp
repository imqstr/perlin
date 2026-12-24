#include "world/level/structure/kinds/Kinds.hpp"

namespace perlin::server::structure {
    void BuildIgloo(Start& start) {
        if (!start.CenterIn({"snowy_taiga", "snowy_plains", "snowy_slopes"})) {
            return;
        }
        Blueprint b("igloo", 7, 5, 7);
        b.Hollow(0, 0, 0, 6, 3, 6, "snow");
        b.Fill(1, 4, 1, 5, 4, 5, "snow");
        b.Fill(3, 1, 0, 3, 2, 0, "air");
        b.Set(1, 1, 1, "crafting_table");
        b.Set(5, 1, 1, "furnace[minecraft:cardinal_direction=south]");
        const int x = start.CenterX(), z = start.CenterZ();
        start.Add(std::move(b), 0, x - 3, start.world.ground(x, z) - 1, z - 3);
    }
}
