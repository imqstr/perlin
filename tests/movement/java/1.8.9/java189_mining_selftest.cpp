#include "world/movement/java/1.8.9/Mining.hpp"
#include "world/movement/java/InteractionRules.hpp"
#include <gtest/gtest.h>
#include <cmath>
using namespace perlin::physics::java189;

namespace {
    uint16_t Raw(int id, int meta = 0) {
        return static_cast<uint16_t>(id * 16 + meta);
    }
    float Progress(int id, MiningConditions c, int meta = 0) {
        return perlin::physics::interact::java189Rules.MiningProgress(Raw(id, meta), c,
                                                                      perlin::physics::interact::ByHand(99));
    }
}
TEST(Java189Mining, ToolsHasteAndFatigue) {
    MiningConditions c;
    EXPECT_NEAR(Progress(1, c), 1.f / 150, 0.000001f) << "hand cannot harvest stone";
    c.item = "minecraft:wooden_pickaxe";
    EXPECT_NEAR(Progress(1, c), 2.f / 45, 0.000001f) << "wood pickaxe stone";
    EXPECT_NEAR(Progress(56, c), 2.f / 300, 0.000001f) << "wood pickaxe diamond ore cannot harvest";
    c.item = "minecraft:diamond_pickaxe";
    EXPECT_NEAR(Progress(56, c), 8.f / 90, 0.000001f) << "diamond pickaxe ore";
    EXPECT_NEAR(Progress(49, c), 8.f / 1500, 0.000001f) << "obsidian harvest";
    c.item = "minecraft:golden_pickaxe";
    EXPECT_NEAR(Progress(49, c), 12.f / 5000, 0.000001f) << "gold cannot harvest obsidian";
    c.item = "minecraft:iron_pickaxe";
    c.efficiency = 3;
    EXPECT_NEAR(Progress(1, c), 16.f / 45, 0.000001f) << "efficiency III";
    c.haste = 2;
    EXPECT_NEAR(Progress(1, c), 16.f * 1.4f / 45, 0.000001f) << "haste II";
    c.fatigue = 3;
    EXPECT_NEAR(Progress(1, c), 16.f * 1.4f * .0027f / 45, 0.000001f) << "fatigue III";
    c.fatigue = 4;
    EXPECT_NEAR(Progress(1, c), 16.f * 1.4f * .00081f / 45, 0.000001f) << "fatigue IV";
}

TEST(Java189Mining, WaterSlowsItDown) {
    MiningConditions c;
    c = {"minecraft:iron_pickaxe"};
    c.onGround = false;
    c.headInWater = true;
    EXPECT_NEAR(Progress(1, c), 6.f / (45 * 25), 0.000001f) << "airborne underwater slowdown";
    c.aquaAffinity = true;
    EXPECT_NEAR(Progress(1, c), 6.f / (45 * 5), 0.000001f) << "aqua affinity";
}

TEST(Java189Mining, ShearsSwordAndShovel) {
    MiningConditions c;
    c = {"minecraft:shears"};
    EXPECT_NEAR(Progress(35, c), 5.f / (.8f * 30), 0.000001f) << "shears wool";
    EXPECT_NEAR(Progress(18, c), 15.f / (.2f * 30), 0.000001f) << "shears leaves";
    EXPECT_NEAR(Progress(30, c), 15.f / (4 * 30), 0.000001f) << "shears cobweb";
    c = {"minecraft:iron_sword"};
    EXPECT_NEAR(Progress(30, c), 15.f / (4 * 30), 0.000001f) << "sword web";
    EXPECT_NEAR(Progress(1, c), 1.f / 150, 0.000001f) << "sword not stone tool";
    c = {"minecraft:diamond_shovel"};
    EXPECT_NEAR(Progress(78, c), 8.f / 3, 0.000001f) << "shovel snow instant";
}

TEST(Java189Mining, HardnessWithoutATool) {
    MiningConditions c;
    c = {};
    EXPECT_EQ(Progress(7, c), 0) << "unbreakable blocks";
    EXPECT_EQ(Progress(166, c), 0);
    EXPECT_EQ(Progress(37, c), 1) << "instant flowers and TNT";
    EXPECT_EQ(Progress(46, c), 1);
    EXPECT_NEAR(Progress(44, c, 8), Progress(44, c, 0), 0.000001f) << "slab metadata preserves hardness";
}

TEST(Java189Mining, EyeInWater) {
    EXPECT_TRUE(EyeInWater(Raw(8), .999)) << "water level at eye";
    EXPECT_FALSE(EyeInWater(Raw(8, 7), .5));
    EXPECT_TRUE(EyeInWater(Raw(9, 8), .999));
    EXPECT_FALSE(EyeInWater(Raw(10), .2)) << "lava not water";
}

TEST(Java189Mining, Reach) {
    EXPECT_EQ(BlockReach(false), 4.5) << "vanilla interaction distances";
    EXPECT_EQ(BlockReach(true), 5);
    EXPECT_EQ(EntityReach(false), 3);
    EXPECT_EQ(EntityReach(true), 6);
}
