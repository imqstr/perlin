#include "client/systems/javashaders/BlockStates.hpp"

#include <gtest/gtest.h>
#include <cstdio>
#include <string>

using namespace perlin::jshader;

TEST(BlockStates, LitFurnace) {
    const JavaBlock b = ToJavaBlock("minecraft:lit_furnace|minecraft:cardinal_direction=north");
    EXPECT_EQ(b.name, "furnace") << "lit_furnace -> furnace";
    EXPECT_TRUE(b.Find("lit")) << "lit_furnace lit=true";
    EXPECT_EQ(*b.Find("lit"), "true");
    EXPECT_TRUE(b.Find("facing")) << "cardinal_direction -> facing";
    EXPECT_EQ(*b.Find("facing"), "north");
}

TEST(BlockStates, HangingLantern) {
    const JavaBlock b = ToJavaBlock("minecraft:lantern|hanging=1");
    EXPECT_EQ(b.name, "lantern");
    EXPECT_TRUE(b.Find("hanging"));
    EXPECT_EQ(*b.Find("hanging"), "true");
}

TEST(BlockStates, UpperTallGrass) {
    const JavaBlock b = ToJavaBlock("minecraft:tall_grass|upper_block_bit=1");
    EXPECT_TRUE(b.Find("half")) << "tall grass upper half";
    EXPECT_EQ(*b.Find("half"), "upper");
}

TEST(BlockStates, SnowNames) {
    const JavaBlock b = ToJavaBlock("minecraft:snow");
    EXPECT_EQ(b.name, "snow_block") << "bedrock snow is java snow_block";
    const JavaBlock l = ToJavaBlock("minecraft:snow_layer|height=3");
    EXPECT_EQ(l.name, "snow") << "snow layer height";
    EXPECT_TRUE(l.Find("layers"));
    EXPECT_EQ(*l.Find("layers"), "4");
}

TEST(BlockStates, Slabs) {
    const JavaBlock b = ToJavaBlock("minecraft:oak_double_slab|minecraft:vertical_half=bottom");
    EXPECT_EQ(b.name, "oak_slab");
    EXPECT_TRUE(b.Find("type"));
    EXPECT_EQ(*b.Find("type"), "double");
    const JavaBlock t = ToJavaBlock("minecraft:oak_slab|minecraft:vertical_half=top");
    EXPECT_TRUE(t.Find("type")) << "top slab";
    EXPECT_EQ(*t.Find("type"), "top");
}

TEST(BlockStates, UnlitCampfire) {
    const JavaBlock b = ToJavaBlock("minecraft:campfire|extinguished=1");
    EXPECT_TRUE(b.Find("lit")) << "campfire extinguished";
    EXPECT_EQ(*b.Find("lit"), "false");
}

TEST(BlockStates, TrialSpawner) {
    const JavaBlock b = ToJavaBlock("minecraft:trial_spawner|trial_spawner_state=2|ominous=1");
    EXPECT_TRUE(b.Find("trial_spawner_state"));
    EXPECT_EQ(*b.Find("trial_spawner_state"), "active");
    EXPECT_TRUE(b.Find("ominous"));
    EXPECT_EQ(*b.Find("ominous"), "true");
}

TEST(BlockStates, WaterCauldron) {
    const JavaBlock b = ToJavaBlock("minecraft:cauldron|fill_level=6|cauldron_liquid=water");
    EXPECT_EQ(b.name, "water_cauldron") << "full water cauldron";
    EXPECT_TRUE(b.Find("level"));
    EXPECT_EQ(*b.Find("level"), "3");
}

TEST(BlockStates, WallTorch) {
    const JavaBlock b = ToJavaBlock("minecraft:torch|torch_facing_direction=north");
    EXPECT_EQ(b.name, "wall_torch");
}

TEST(BlockStates, Rails) {
    const char* const shapes[] = {"north_south",     "east_west",       "ascending_east", "ascending_west",
                                  "ascending_north", "ascending_south", "south_east",     "south_west",
                                  "north_west",      "north_east"};
    for (int direction = 0; direction < 10; ++direction) {
        const JavaBlock rail = ToJavaBlock("minecraft:rail|rail_direction=" + std::to_string(direction));
        EXPECT_TRUE(rail.Find("shape"));
        EXPECT_EQ(*rail.Find("shape"), shapes[direction]);
    }
    const JavaBlock powered = ToJavaBlock("minecraft:golden_rail|rail_direction=4|rail_data_bit=1");
    EXPECT_EQ(powered.name, "powered_rail") << "powered rail slope";
    EXPECT_TRUE(powered.Find("shape"));
    EXPECT_EQ(*powered.Find("shape"), "ascending_north");
    EXPECT_TRUE(powered.Find("powered"));
    EXPECT_EQ(*powered.Find("powered"), "true");
    EXPECT_FALSE(ToJavaBlock("minecraft:rail|rail_direction=10").Find("shape")) << "unknown rail shape";
    const char* const facings[] = {"north", "south", "west", "east"};
    for (int direction = 2; direction <= 5; ++direction) {
        const JavaBlock ladder =
            ToJavaBlock("minecraft:ladder|facing_direction=" + std::to_string(direction));
        EXPECT_TRUE(ladder.Find("facing"));
        EXPECT_EQ(*ladder.Find("facing"), facings[direction - 2]);
    }
}

TEST(BlockStates, MatcherPicksTheRightId) {
    BlockIdMatcher m;
    m.Build({{10, {"minecraft:lantern:hanging=false"}},
             {11, {"lantern:hanging=true", "minecraft:furnace:lit=true"}},
             {12, {"furnace", "oak_leaves:waterlogged=false", "stone:nonexistent=1"}},
             {13, {"oak_leaves"}},
             {14, {"%leaves"}},
             {15, {"othermod:thing"}}});
    EXPECT_EQ(m.Match(ToJavaBlock("minecraft:lantern|hanging=0")), 10) << "lantern standing";
    EXPECT_EQ(m.Match(ToJavaBlock("minecraft:lantern|hanging=1")), 11);
    EXPECT_EQ(m.Match(ToJavaBlock("minecraft:lit_furnace")), 11);
    EXPECT_EQ(m.Match(ToJavaBlock("minecraft:furnace")), 12) << "unlit furnace";
    EXPECT_EQ(m.Match(ToJavaBlock("minecraft:oak_leaves")), 12) << "leaves, not waterlogged";
    EXPECT_EQ(m.Match(ToJavaBlock("minecraft:birch_leaves")), 14) << "leaves tag";
    EXPECT_EQ(m.Match(ToJavaBlock("minecraft:stone")), 12) << "missing property ignored";
    EXPECT_EQ(m.Match(ToJavaBlock("minecraft:dirt")), -1);
}

TEST(BlockStates, LastEntityLineWins) {
    const auto ids = FlatIdMap({{1, {"minecraft:zombie", "skeleton"}}, {2, {"zombie"}}, {3, {"mod:x"}}});
    EXPECT_EQ(ids.at("zombie"), 2) << "last entity line wins";
    EXPECT_EQ(ids.at("skeleton"), 1) << "plain name";
    EXPECT_FALSE(ids.contains("x")) << "other namespace skipped";
    EXPECT_EQ(JavaEntityName("minecraft:zombie_pigman"), "zombified_piglin") << "entity rename";
    EXPECT_EQ(JavaItemName("minecraft:record_cat"), "music_disc_cat");
}
