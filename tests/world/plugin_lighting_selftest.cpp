#include "world/level/lighting/PluginLighting.hpp"
#include <gtest/gtest.h>
#include <cstdlib>
using namespace perlin;

TEST(PluginLighting, PluginsShareTheRules) {
    PluginLighting lights;
    bool changed = false;
    auto expect = [&](int e, int o) {
        int em = 2, op = 15;
        lights.Apply("minecraft:stone", em, op);
        EXPECT_EQ(em, e);
        EXPECT_EQ(op, o);
    };
    expect(2, 15);
    EXPECT_TRUE(lights.Replace("b", {{"stone", 12, 3}}, changed));
    EXPECT_TRUE(changed);
    expect(12, 3);
    EXPECT_TRUE(lights.Replace("a", {{"minecraft:stone", 0, -1}}, changed));
    EXPECT_TRUE(changed);
    expect(0, 3);
    EXPECT_TRUE(lights.Replace("a", {{"stone", 0, -1}}, changed));
    EXPECT_FALSE(changed);
    EXPECT_FALSE(lights.Replace("a", {{"stone", 16, -1}}, changed));
    expect(0, 3);
    EXPECT_FALSE(lights.Replace("a", {{"stone", 1, -1}, {"minecraft:stone", 2, 0}}, changed));
    expect(0, 3);
    EXPECT_FALSE(lights.Replace("a", {{"minecraft:air", 15, 0}}, changed));
    EXPECT_FALSE(lights.Replace("a", {{"bad:thing:other", 1, 1}}, changed));
    EXPECT_FALSE(lights.Replace("a", {{"stone", -1, -1}}, changed));
    EXPECT_TRUE(lights.SetFullbright("a", true));
    EXPECT_FALSE(lights.SetFullbright("b", true));
    EXPECT_TRUE(lights.Fullbright());
    EXPECT_TRUE(lights.OwnFullbright("a"));
    EXPECT_TRUE(lights.OwnFullbright("b"));
    EXPECT_TRUE(lights.Drop("a"));
    expect(12, 3);
    EXPECT_TRUE(lights.Fullbright());
    EXPECT_FALSE(lights.OwnFullbright("a"));
    EXPECT_TRUE(lights.Drop("b"));
    expect(2, 15);
    EXPECT_FALSE(lights.Fullbright());
    EXPECT_FALSE(lights.Drop("b"));
    EXPECT_TRUE(lights.Rules("b").empty());
}

TEST(PluginLighting, RulesHaveALimit) {
    PluginLighting lights;
    bool changed = false;
    std::vector<PluginLightRule> max;
    for (size_t i = 0; i < PluginLighting::MaxRules; i++)
        max.push_back({"test:block" + std::to_string(i), 15, -1});
    for (size_t i = 0; i < PluginLighting::MaxTotal / PluginLighting::MaxRules; i++)
        EXPECT_TRUE(lights.Replace(std::to_string(i), max, changed));
    EXPECT_FALSE(lights.Replace("overflow", {{"stone", 15, -1}}, changed));
    EXPECT_TRUE(lights.Replace("0", {}, changed));
    EXPECT_TRUE(lights.Replace("overflow", {{"stone", 15, -1}}, changed));
    max.push_back({"test:extra", 1, 1});
    EXPECT_FALSE(lights.Replace("0", max, changed));
}
