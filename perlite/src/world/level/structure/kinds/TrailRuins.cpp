#include "world/level/structure/kinds/Kinds.hpp"

namespace perlin::server::structure {
    void BuildTrailRuins(Start& start) {
        if (!start.CenterIn({"taiga", "snowy_taiga", "old_growth_pine_taiga", "old_growth_spruce_taiga",
                             "old_growth_birch_forest", "jungle"})) {
            return;
        }
        Blueprint b("trail_ruins", 9, 11, 9);
        b.Hollow(0, 0, 0, 8, 9, 8, "hardened_clay");
        b.Fill(2, 0, 2, 6, 1, 6, "gravel");
        for (int i = 0; i < 5; ++i) {
            const int z = 2 + start.random.NextInt(5), x = 2 + start.random.NextInt(5);
            b.Set(x, 1, z, "suspicious_gravel");
        }
        const int x = start.CenterX(), z = start.CenterZ();
        start.Add(std::move(b), 0, x - 4, start.world.ground(x, z) - 9, z - 4);
    }
}
