#include "world/level/structure/kinds/Kinds.hpp"

namespace perlin::server::structure {
    void BuildRuinedPortal(Start& start) {
        Blueprint b("ruined_portal", 9, 8, 7);
        b.Fill(0, 0, 0, 8, 0, 6, "netherrack");
        b.Fill(2, 1, 3, 2, 5, 3, "obsidian");
        b.Fill(6, 1, 3, 6, 4, 3, "obsidian");
        b.Fill(2, 1, 3, 6, 1, 3, "obsidian");
        b.Set(6, 3, 3, "crying_obsidian");
        b.Set(4, 1, 4, "gold_block");
        b.Chest(7, 1, 4, "north", "chests/ruined_portal");
        const int x = start.CenterX(), z = start.CenterZ();
        start.Add(std::move(b), 0, x - 4, start.world.ground(x, z) - 1, z - 3);
    }
}
