#include "client/application/PreviewItems.hpp"

#include "util/Env.hpp"

#include <algorithm>
#include <cstdlib>
#include <string>

namespace perlin {
    void fillPreviewItems(Equipment& equipment) {
        static const struct {
            const char* name;
            int count;
            int maxDamage;
            int aux;
        } kItems[9] = {{"minecraft:diamond_sword", 1, 1561, 120},
                       {"minecraft:grass_block", 64, 0, 0},
                       {"minecraft:oak_planks", 12, 0, 0},
                       {"minecraft:torch", 33, 0, 0},
                       {"minecraft:apple", 5, 0, 0},
                       {"minecraft:cooked_beef", 2, 0, 0},
                       {"minecraft:iron_pickaxe", 1, 250, 40},
                       {"minecraft:oak_log", 20, 0, 0},
                       {"minecraft:bucket", 1, 0, 0}};
        const bool enchanted = PERLIN_ENV("PERLIN_PREVIEW_ENCHANT") != nullptr;
        for (int i = 0; i < 9; i++) {
            ui::HudItem& item = equipment.hotbar[i];
            item = {};
            item.name = kItems[i].name;
            item.count = kItems[i].count;
            item.maxDamage = kItems[i].maxDamage;
            item.aux = kItems[i].aux;
            item.enchanted = enchanted;
            if (enchanted)
                item.enchants = {{9, 3}, {12, 2}, {17, 3}, {26, 1}};
            item.nbtTags = 2;
        }
        if (const char* name = PERLIN_ENV("PERLIN_PREVIEW_ITEM")) {
            ui::HudItem& item = equipment.hotbar[equipment.selected];
            item.name = name;
            item.count = 1;
            item.maxDamage = item.aux = 0;
        }
        if (const char* list = PERLIN_ENV("PERLIN_PREVIEW_ITEMS")) {
            const std::string all = list;
            size_t at = 0;
            for (int i = 0; i < 9 && at <= all.size(); i++) {
                const size_t comma = std::min(all.find(',', at), all.size());
                ui::HudItem& item = equipment.hotbar[i];
                item = {};
                item.name = all.substr(at, comma - at);
                item.count = 1;
                if (const char* dye = PERLIN_ENV("PERLIN_PREVIEW_DYE")) {
                    item.hasColor = true;
                    item.color = static_cast<int32_t>(std::strtoul(dye, nullptr, 16));
                }
                at = comma + 1;
            }
        }
        if (PERLIN_ENV("PERLIN_PREVIEW_EMPTYHAND"))
            equipment.hotbar[equipment.selected] = {};
    }
}
