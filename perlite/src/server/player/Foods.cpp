#include "server/player/Foods.hpp"

#include "world/level/block/BlockCatalog.hpp"

#include <string_view>
#include <unordered_map>

namespace perlin::server {
    namespace {
        const std::unordered_map<std::string_view, FoodInfo> kFoods = {
            {"apple", {4, 2.4f}},
            {"potion", {0, 0.0f, true, 32, "minecraft:glass_bottle"}},
            {"baked_potato", {5, 6.0f}},
            {"beef", {3, 1.8f}},
            {"beetroot", {1, 1.2f}},
            {"beetroot_soup", {6, 7.2f, false, 32, "minecraft:bowl"}},
            {"bread", {5, 6.0f}},
            {"carrot", {3, 3.6f}},
            {"chicken", {2, 1.2f}},
            {"chorus_fruit", {4, 2.4f, true}},
            {"cod", {2, 0.4f}},
            {"cooked_beef", {8, 12.8f}},
            {"cooked_chicken", {6, 7.2f}},
            {"cooked_cod", {5, 6.0f}},
            {"cooked_mutton", {6, 9.6f}},
            {"cooked_porkchop", {8, 12.8f}},
            {"cooked_rabbit", {5, 6.0f}},
            {"cooked_salmon", {6, 9.6f}},
            {"cookie", {2, 0.4f}},
            {"dried_kelp", {1, 0.6f, false, 16}},
            {"enchanted_golden_apple", {4, 9.6f, true}},
            {"golden_apple", {4, 9.6f, true}},
            {"glow_berries", {2, 0.4f}},
            {"golden_carrot", {6, 14.4f}},
            {"honey_bottle", {6, 1.2f, false, 40, "minecraft:glass_bottle"}},
            {"melon_slice", {2, 1.2f}},
            {"mushroom_stew", {6, 7.2f, false, 32, "minecraft:bowl"}},
            {"mutton", {2, 1.2f}},
            {"poisonous_potato", {2, 1.2f}},
            {"porkchop", {3, 1.8f}},
            {"potato", {1, 0.6f}},
            {"pufferfish", {1, 0.2f}},
            {"pumpkin_pie", {8, 4.8f}},
            {"rabbit", {3, 1.8f}},
            {"rabbit_stew", {10, 12.0f, false, 32, "minecraft:bowl"}},
            {"rotten_flesh", {4, 0.8f}},
            {"salmon", {2, 0.4f}},
            {"spider_eye", {2, 3.2f}},
            {"suspicious_stew", {6, 7.2f, true, 32, "minecraft:bowl"}},
            {"sweet_berries", {2, 0.4f}},
            {"tropical_fish", {1, 0.2f}},
            {"milk_bucket", {0, 0.0f, true, 32, "minecraft:bucket"}},
        };
    }

    std::optional<FoodInfo> FoodOf(const std::string& item) {
        std::string_view name = item;
        if (name.starts_with("minecraft:"))
            name.remove_prefix(10);
        else if (name.contains(':')) {
            const CatalogItem* def = BlockCatalog::Instance().ItemByName(item);
            if (!def || !def->custom)
                return std::nullopt;
            if (def->custom->nutrition == 0)
                return FoodOf(def->custom->base);
            return FoodInfo{.nutrition = def->custom->nutrition, .saturation = def->custom->saturation};
        }
        if (name == "clownfish")
            name = "tropical_fish";
        if (name == "appleEnchanted")
            name = "enchanted_golden_apple";
        const auto it = kFoods.find(name);
        return it == kFoods.end() ? std::nullopt : std::optional(it->second);
    }
}
