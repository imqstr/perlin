#include "world/item/Items.hpp"

#include <gtest/gtest.h>
#include <algorithm>
#include <cstdint>
#include <limits>
#include <string>
#include <string_view>
#include <utility>

using namespace perlin::items;

TEST(ItemDefinitions, TablesAreSortedAndUnique) {
    const auto strict = [](const auto& rows) {
        return std::ranges::adjacent_find(rows, [](const auto& a, const auto& b) {
                   return a.name >= b.name;
               }) == rows.end();
    };
    EXPECT_TRUE(strict(kItems)) << "the tables are sorted and have no duplicate";
    EXPECT_TRUE(strict(kFamilies));
    for (const auto& [name, item] : kItems) {
        EXPECT_EQ(&find(name), &item) << std::string(name) + " is found with and without its namespace";
        EXPECT_EQ(&find("minecraft:" + std::string(name)), &item)
            << std::string(name) + " is found with and without its namespace";
    }
}

TEST(ItemDefinitions, StacksDurabilityAndArmour) {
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
        EXPECT_EQ(find(name).maxStack, count) << std::string(name) + " has its stack size";
    }

    EXPECT_EQ(find("minecraft:iron_pickaxe").maxDurability, 250)
        << "durability comes from the material and the piece";
    EXPECT_EQ(find("turtle_helmet").maxDurability, 275);
    EXPECT_EQ(find("netherite_chestplate").maxDurability, 592);
    EXPECT_EQ(find("stick").maxDurability, 0);
    EXPECT_EQ(find("wooden_spear").maxDurability, 60) << "a spear wears out by its own numbers";
    EXPECT_EQ(find("diamond_spear").maxDurability, 1560);
    EXPECT_EQ(find("diamond_leggings").armorPoints, 6) << "armour has a slot and points";
    EXPECT_EQ(find("elytra").armorPoints, 0);
    EXPECT_EQ(find("elytra").armorSlot, ArmorSlot::Chest);
    EXPECT_EQ(find("creeper_head").armorSlot, ArmorSlot::Head);
    EXPECT_TRUE(find("elytra").glides) << "only an elytra glides";
    EXPECT_FALSE(find("diamond_chestplate").glides);
}

TEST(ItemDefinitions, UseTimes) {
    const auto& crossbow = find("minecraft:crossbow");
    EXPECT_EQ(useTicks(crossbow, 0), 25) << "Quick Charge shortens the draw of a crossbow past zero";
    EXPECT_EQ(useTicks(crossbow, -1), 25);
    EXPECT_EQ(useTicks(crossbow, 3), 10);
    EXPECT_EQ(useTicks(crossbow, 5), 0);
    EXPECT_EQ(useTicks(crossbow, 6), -5);
    EXPECT_EQ(useTicks(crossbow, std::numeric_limits<int32_t>::max()), -2147483618);
    EXPECT_EQ(useTicks(find("bow"), 3), 72000) << "Quick Charge changes no other item";
    EXPECT_EQ(useTicks(find("apple"), 3), 32);
    EXPECT_EQ(find("dried_kelp").useTicks, 16) << "some food takes its own time";
    EXPECT_EQ(find("honey_bottle").useTicks, 40);

    EXPECT_TRUE(canConsume(find("bread"), 19)) << "a full player may only have what is always edible";
    EXPECT_FALSE(canConsume(find("bread"), 20));
    EXPECT_TRUE(canConsume(find("golden_apple"), 20));
    EXPECT_TRUE(canConsume(find("potion"), 20));
    EXPECT_FALSE(canConsume(find("stick"), 0));
    EXPECT_TRUE(isAmmoFor(find("bow"), find("tipped_arrow"))) << "a weapon takes its own ammunition";
    EXPECT_FALSE(isAmmoFor(find("bow"), find("firework_rocket")));
    EXPECT_TRUE(isAmmoFor(crossbow, find("firework_rocket")));
    EXPECT_FALSE(isAmmoFor(find("trident"), find("arrow")));

    EXPECT_EQ(&find("example:bow"), &kPlainItem) << "the name of a server item grants nothing";
    EXPECT_EQ(&find("example:oak_sign"), &kPlainItem);
    EXPECT_EQ(toolKind("example:ruby_pickaxe"), ToolKind::Pickaxe) << "a server item is a tool by its ending";
    EXPECT_EQ(toolKind("example:mace"), ToolKind::None);
    EXPECT_EQ(toolKind("mace"), ToolKind::Mace);
}
