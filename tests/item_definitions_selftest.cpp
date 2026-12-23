#include "world/item/Items.hpp"

#include <algorithm>
#include <cstdint>
#include <iostream>
#include <limits>
#include <string>
#include <string_view>
#include <utility>

using namespace perlin::items;

static int failures = 0;

static void check(bool ok, std::string_view what) {
    if (!ok) {
        ++failures;
        std::cerr << "FAIL: " << what << '\n';
    }
}

int main() {
    const auto strict = [](const auto& rows) {
        return std::ranges::adjacent_find(rows, [](const auto& a, const auto& b) {
                   return a.name >= b.name;
               }) == rows.end();
    };
    check(strict(kItems) && strict(kFamilies), "the tables are sorted and have no duplicate");
    for (const auto& [name, item] : kItems) {
        check(&find(name) == &item && &find("minecraft:" + std::string(name)) == &item,
              std::string(name) + " is found with and without its namespace");
    }

    constexpr std::pair<std::string_view, int> stacks[] = {
        {"book", 64},           {"enchanted_book", 1}, {"wind_charge", 64},     {"ender_pearl", 16},
        {"milk_bucket", 1},     {"diamond_helmet", 1}, {"iron_ingot", 64},      {"oak_hanging_sign", 16},
        {"cake", 64},           {"armor_stand", 64},   {"written_book", 16},    {"banner", 16},
        {"blue_egg", 16},       {"brown_egg", 16},     {"straw_bed", 16},       {"bed", 1},
        {"black_cushion", 16},  {"goat_horn", 1},      {"iron_spear", 1},       {"diamond_nautilus_armor", 1},
        {"potion", 1},          {"splash_potion", 1},  {"lingering_potion", 1}, {"oak_chest_boat", 1},
        {"red_shulker_box", 1}, {"music_disc_cat", 1},
    };
    for (const auto& [name, count] : stacks) {
        check(find(name).maxStack == count, std::string(name) + " has its stack size");
    }

    check(find("minecraft:iron_pickaxe").maxDurability == 250 && find("turtle_helmet").maxDurability == 275 &&
              find("netherite_chestplate").maxDurability == 592 && find("stick").maxDurability == 0,
          "durability comes from the material and the piece");
    check(find("wooden_spear").maxDurability == 60 && find("diamond_spear").maxDurability == 1560,
          "a spear wears out by its own numbers");
    check(find("diamond_leggings").armorPoints == 6 && find("elytra").armorPoints == 0 &&
              find("elytra").armorSlot == ArmorSlot::Chest &&
              find("creeper_head").armorSlot == ArmorSlot::Head,
          "armour has a slot and points");
    check(find("elytra").glides && !find("diamond_chestplate").glides, "only an elytra glides");

    const auto& crossbow = find("minecraft:crossbow");
    check(useTicks(crossbow, 0) == 25 && useTicks(crossbow, -1) == 25 && useTicks(crossbow, 3) == 10 &&
              useTicks(crossbow, 5) == 0 && useTicks(crossbow, 6) == -5 &&
              useTicks(crossbow, std::numeric_limits<int32_t>::max()) == -2147483618,
          "Quick Charge shortens the draw of a crossbow past zero");
    check(useTicks(find("bow"), 3) == 72000 && useTicks(find("apple"), 3) == 32,
          "Quick Charge changes no other item");
    check(find("dried_kelp").useTicks == 16 && find("honey_bottle").useTicks == 40,
          "some food takes its own time");

    check(canConsume(find("bread"), 19) && !canConsume(find("bread"), 20) &&
              canConsume(find("golden_apple"), 20) && canConsume(find("potion"), 20) &&
              !canConsume(find("stick"), 0),
          "a full player may only have what is always edible");
    check(isAmmoFor(find("bow"), find("tipped_arrow")) && !isAmmoFor(find("bow"), find("firework_rocket")) &&
              isAmmoFor(crossbow, find("firework_rocket")) && !isAmmoFor(find("trident"), find("arrow")),
          "a weapon takes its own ammunition");

    check(&find("example:bow") == &kPlainItem && &find("example:oak_sign") == &kPlainItem,
          "the name of a server item grants nothing");
    check(toolKind("example:ruby_pickaxe") == ToolKind::Pickaxe &&
              toolKind("example:mace") == ToolKind::None && toolKind("mace") == ToolKind::Mace,
          "a server item is a tool by its ending");

    if (failures == 0) {
        std::cout << "item definitions ok\n";
    }
    return failures != 0;
}
