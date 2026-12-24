#include "client/systems/blocks/RayTextureSet.hpp"

#include <gtest/gtest.h>

using namespace perlin::raymaterials;

TEST(RayMaterials, DecodesTextureSets) {
    int loads = 0;
    const auto load = [&](const std::string& name, perlin::Texture& out) {
        ++loads;
        if (name == "stone mer.tga") {
            out = {1, 1, {45, 128, 32, 255}};
            return true;
        }
        if (name == "relief.png") {
            out = {16, 16, std::vector<uint8_t>(16 * 16 * 4)};
            out.pixels[4] = 255;
            return true;
        }
        if (name == "bad.png") {
            out = {16, 16, {255}};
            return true;
        }
        return false;
    };
    Atlas atlas;
    EXPECT_TRUE(atlas.Bytes().empty());
    EXPECT_FALSE(atlas.Emission(0));
    EXPECT_TRUE(Decode("bad", load).Empty());
    EXPECT_TRUE(
        Decode(R"({"minecraft:texture_set":{"normal":"../bad","heightmap":"C:\\bad"}})", load).Empty());
    EXPECT_EQ(loads, 0);
    EXPECT_TRUE(Decode(R"({"minecraft:texture_set":{"normal":"bad.png"}})", load).Empty());
    auto maps = Decode(R"({"minecraft:texture_set":{
        "metalness_emissive_roughness":"stone mer", "heightmap":"relief.png"}})",
                       load);
    EXPECT_EQ(loads, 4);
    atlas.Add(8191, maps);
    EXPECT_EQ(atlas.Count(), 1);
    EXPECT_EQ(atlas.Emission(8191), 8);
    EXPECT_EQ(atlas.Emission(8192), 0);
    const auto bytes = atlas.Bytes();
    ASSERT_EQ(bytes.size(), kWidth * (kHeader + 32) * 4);
    EXPECT_EQ(bytes[8191 * 4 + 2], 3);
    EXPECT_EQ(bytes[8191 * 4 + 3], 128);
    EXPECT_EQ(bytes[kHeader * kWidth * 4], 45);
    EXPECT_EQ(bytes[kHeader * kWidth * 4 + 2], 32);
    EXPECT_LT(bytes[(kHeader + 16) * kWidth * 4], 128);
    EXPECT_EQ(bytes[(kHeader + 16) * kWidth * 4 + 1], 128);
    maps = Decode(R"({"minecraft:texture_set":{
        "metalness_emissive_roughness":[255,255,0],"normal":[128,128,255],"heightmap":"ignored"}})",
                  load);
    EXPECT_EQ(loads, 4);
    EXPECT_EQ(maps.normal.width, 1);
    EXPECT_TRUE(maps.height.pixels.empty());
    for (int i = 0; i < 64; ++i)
        atlas.Add(i, maps);
    EXPECT_EQ(atlas.Bytes()[63 * 4], 0);
    EXPECT_EQ(atlas.Bytes()[63 * 4 + 1], 1);
    EXPECT_EQ(atlas.Bytes()[(kHeader + 32) * kWidth * 4], 255);
    EXPECT_EQ(atlas.Emission(63), 15);
    EXPECT_EQ(atlas.Bytes()[64 * 4 + 2], 0);
    EXPECT_EQ(atlas.Emission(64), 0);
}
