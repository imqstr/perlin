#include "client/systems/multiplayer/OffhandParity.hpp"
#include "client/systems/player/OffhandRules.hpp"

#include <gtest/gtest.h>

using namespace perlin;
namespace {}

TEST(OffhandParity, KnowsTheServerPackNames) {
    for (auto name :
         {"offhand", "off_hand", "Off-hand Parity", "offhand_parity", "offhand_parity_experiment"})
        EXPECT_TRUE(offhand::IsParityExperiment(name));
    for (auto name : {"", "upcoming_creator_features", "nether_spawning_rebalancing", "offhand_disabled"})
        EXPECT_FALSE(offhand::IsParityExperiment(name));
    for (auto name : {"minecraft:stone", "minecraft:diamond_sword", "minecraft:apple", "custom:thing"}) {
        EXPECT_TRUE(offhand::Allowed(name, true));
        EXPECT_FALSE(offhand::Allowed(name, false));
    }
    for (auto name : {"minecraft:shield", "minecraft:arrow", "minecraft:totem_of_undying"}) {
        EXPECT_TRUE(offhand::Allowed(name, true));
        EXPECT_TRUE(offhand::Allowed(name, false));
    }
    EXPECT_FALSE(offhand::Allowed("", true));
}

TEST(OffhandParity, ShieldsUseTheOffhand) {
    ui::HudItem empty, shield, sword, axe, apple, block;
    shield.name = "minecraft:shield";
    shield.count = 1;
    sword.name = "minecraft:diamond_sword";
    sword.count = 1;
    axe.name = "minecraft:diamond_axe";
    axe.count = 1;
    apple.name = "minecraft:apple";
    apple.count = 1;
    block.name = "minecraft:stone";
    block.count = 64;
    block.blockRuntimeId = 1;
    EXPECT_TRUE(offhand::UseOffhand(empty, shield, true));
    EXPECT_FALSE(offhand::UseOffhand(empty, shield, false));
    EXPECT_TRUE(offhand::UseOffhand(sword, shield, true));
    EXPECT_TRUE(offhand::UseOffhand(axe, shield, true, "minecraft:stone"));
    EXPECT_FALSE(offhand::UseOffhand(axe, shield, true, "minecraft:oak_log"));
    EXPECT_FALSE(offhand::UseOffhand(apple, shield, true));
    EXPECT_FALSE(offhand::UseOffhand(block, shield, true));
    EXPECT_TRUE(offhand::UseOffhand(sword, block, true));
}
