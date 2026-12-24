#include "world/level/structure/kinds/Kinds.hpp"

#include <array>
#include <cstdlib>

namespace perlin::server::structure {
    namespace {
        struct Style {
            std::array<std::string_view, 2> biomes;
            std::string_view wall, roof;
        };
        // By VillageStyle.
        constexpr Style kStyles[] = {{{"plains", "meadow"}, "oak_planks", "oak_planks"},
                                     {{"desert"}, "sandstone", "cut_sandstone"},
                                     {{"savanna"}, "acacia_planks", "acacia_planks"},
                                     {{"snowy_plains"}, "spruce_planks", "spruce_planks"},
                                     {{"taiga"}, "spruce_planks", "spruce_planks"}};

        Blueprint Well() {
            Blueprint b("village_well", 7, 5, 7);
            b.Fill(1, 0, 1, 5, 0, 5, "cobblestone");
            b.Hollow(1, 1, 1, 5, 3, 5, "cobblestone", "");
            b.Fill(2, 2, 2, 4, 3, 4, "water");
            b.Fill(1, 3, 1, 5, 3, 5, "air");
            b.Mob(0, 1, 0, "minecraft:villager_v2");
            return b;
        }

        Blueprint House(std::string_view wall, std::string_view roof) {
            Blueprint b("village_house", 7, 7, 7);
            b.Hollow(0, 0, 0, 6, 4, 6, wall);
            b.Fill(3, 1, 0, 3, 2, 0, "air");
            b.Set(0, 2, 3, "glass");
            b.Set(6, 2, 3, "glass");
            for (int h = 0; h < 3; ++h) {
                b.Fill(h, 4 + h, 0, 6 - h, 4 + h, 6, roof);
            }
            b.Set(1, 1, 1, "crafting_table");
            b.Set(5, 1, 5, "torch[torch_facing_direction=top]");
            b.Chest(5, 1, 1, "south", "chests/village/village_plains_house");
            b.Mob(3, 1, 3, "minecraft:villager_v2");
            for (int x = 0; x < 7; ++x) {
                for (int z = 0; z < 7; ++z) {
                    b.Support(x, z);
                }
            }
            return b;
        }
    }

    void BuildVillage(Start& start, VillageStyle villageStyle) {
        const int x = start.CenterX(), z = start.CenterZ();
        const int ground = start.world.ground(x, z);
        const Style& style = kStyles[static_cast<size_t>(villageStyle)];
        if (!start.CenterIn({style.biomes[0], style.biomes[1]})) {
            return;
        }
        start.Add(Well(), 0, x - 3, ground - 1, z - 3);
        const auto house = std::make_shared<const Blueprint>(House(style.wall, style.roof));
        const int houses = 4 + start.random.NextInt(3);
        for (int i = 0; i < houses; ++i) {
            const int hx = x + (i % 2 ? 10 : -17), hz = z - 17 + (i / 2) * 13;
            const int y = start.world.ground(hx + 3, hz + 3) - 1;
            if (std::abs(y - ground) <= 12) {
                start.Add(house, 0, hx, y, hz);
            }
        }
    }
}
