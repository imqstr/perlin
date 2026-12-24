#include "world/level/block/BlockDefinition.hpp"

#include <gtest/gtest.h>
#include <algorithm>
#include <string>
#include <string_view>

using namespace perlin::blocks;

TEST(BlockDefinitions, DescribeFamilies) {
    for (const auto& [name, block] : kBlocks) {
        EXPECT_EQ(&find(name), &block) << std::string(name) + " is found with and without its namespace";
        EXPECT_EQ(&find("minecraft:" + std::string(name)), &block)
            << std::string(name) + " is found with and without its namespace";
    }
    EXPECT_TRUE(find("water").replaceable) << "water gives way to a block";
    EXPECT_FALSE(find("stone").replaceable);
    EXPECT_TRUE(find("oak_door").interactive) << "doors open by hand unless they are iron";
    EXPECT_TRUE(find("trapdoor").interactive);
    EXPECT_TRUE(find("oak_trapdoor").interactive);
    EXPECT_FALSE(find("iron_door").interactive);
    EXPECT_FALSE(find("iron_trapdoor").interactive);
    EXPECT_TRUE(find("iron_door").needsSupportBelow) << "a door stands on the block below";
    EXPECT_TRUE(find("iron_door").breaksWholeStack);
    EXPECT_FALSE(find("trapdoor").needsSupportBelow);
    EXPECT_TRUE(find("waxed_exposed_copper_chest").interactive)
        << "a server block belongs to a family by its ending";
    EXPECT_TRUE(find("example:chest").interactive);
    EXPECT_TRUE(find("example:oak_door").interactive);
    EXPECT_FALSE(find("example:furnace").interactive);
    EXPECT_TRUE(find("black_candle_cake").needsSupportBelow) << "the longest ending wins";
    EXPECT_FALSE(find("candle_cake").needsSupportBelow);
    EXPECT_EQ(find("soul_torch").ambient, AmbientParticles::SoulTorch) << "a torch emits particles";
    EXPECT_EQ(find("stone").ambient, AmbientParticles::None);
}

TEST(BlockDefinitions, TellWhatHoldsLiquid) {
    const auto wall = [](std::string_view name) {
        return find(name).liquidWall;
    };
    EXPECT_FALSE(wall("stone")) << "a full block follows from its collision box";
    for (const char* name : {"acacia_wall_sign", "oak_hanging_sign", "stone_button", "wooden_pressure_plate",
                             "fence_gate", "spruce_fence_gate", "standing_banner"}) {
        ASSERT_TRUE(wall(name)) << name;
        EXPECT_TRUE(wall(name)->stopsFlow) << name;
        EXPECT_TRUE(wall(name)->guidesFall) << name;
    }
    for (const char* name : {"white_carpet", "snow_layer", "red_candle", "player_head", "scaffolding"}) {
        ASSERT_TRUE(wall(name)) << name;
        EXPECT_FALSE(wall(name)->stopsFlow) << name;
        EXPECT_FALSE(wall(name)->guidesFall) << name;
    }
    EXPECT_FALSE(wall("campfire")->stopsFlow);
    EXPECT_TRUE(wall("campfire")->guidesFall);
    EXPECT_TRUE(wall("powder_snow")->stopsFlow);
    EXPECT_FALSE(wall("powder_snow")->guidesFall);
}
