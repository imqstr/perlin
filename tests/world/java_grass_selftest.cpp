#include "client/systems/blocks/JavaGrass.hpp"
#include "client/systems/resources/PackRoots.hpp"

#include <gtest/gtest.h>

using namespace perlin;
TEST(JavaGrass, BiomeColors) {
    const auto color = [&](std::string_view name) {
        const auto* b = JavaFoliageBiome(name);
        return b ? JavaGrassRgb(*b) : 0u;
    };
    EXPECT_EQ(color("minecraft:plains"), 0x91bd59);
    EXPECT_EQ(color("minecraft:forest"), 0x79c05a);
    EXPECT_EQ(color("minecraft:roofed_forest"), 0x507a32) << "dark forest alias";
    EXPECT_EQ(color("minecraft:ice_plains"), 0x80b497) << "snowy plains alias";
    EXPECT_EQ(color("minecraft:pale_garden"), 0x778272);
    EXPECT_EQ(color("minecraft:cherry_grove"), 0xb6db61);
    EXPECT_EQ(color("minecraft:mesa"), 0x90814d) << "badlands alias";
    EXPECT_EQ(color("minecraft:taiga"), 0x86b783);
    EXPECT_EQ(color("fixture:plains"), 0) << "custom namespace is not vanilla";
    EXPECT_TRUE(JavaGrassPlant("minecraft:bush")) << "grass plants";
    EXPECT_TRUE(JavaGrassPlant("minecraft:fern"));
    EXPECT_TRUE(JavaGrassPlant("minecraft:short_grass"));
    EXPECT_FALSE(JavaGrassPlant("minecraft:dead_bush")) << "untinted plants";
    EXPECT_FALSE(JavaGrassPlant("minecraft:firefly_bush"));
    EXPECT_FALSE(JavaGrassPlant("custom:bush"));
    EXPECT_EQ(JavaDarkForestGrass(0x79c05a), 0x507a32) << "dark forest modifier";
    EXPECT_EQ(JavaSwampGrassRgb(0, 0), 0x6a7039) << "swamp origin";
}

TEST(JavaGrass, SwampsHaveTwoColors) {
    bool dark = false, light = false;
    for (int x = -300; x < 300; x += 11)
        for (int z = -300; z < 300; z += 7) {
            auto c = JavaSwampGrassRgb(x, z);
            dark |= c == 0x4c763c;
            light |= c == 0x6a7039;
        }
    EXPECT_TRUE(dark) << "swamp spatial colors";
    EXPECT_TRUE(light);
}

TEST(JavaGrass, FindsBiomeOnlyPacks) {
    auto roots = packroots::Discover({"Nested/manifest.json", "Nested/biomes/swamp.client_biome.json"});
    ASSERT_EQ(roots.size(), 1) << "biome only pack";
    EXPECT_EQ(roots[0].prefix, "Nested/");
    EXPECT_FALSE(roots[0].java);
    roots = packroots::Discover({"biomes_client.json"});
    ASSERT_EQ(roots.size(), 1) << "legacy biome pack";
    EXPECT_TRUE(roots[0].prefix.empty());
}
