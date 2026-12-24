#include "world/level/chunk/ViewDistance.hpp"
#include "client/systems/blocks/JavaFoliage.hpp"
#include <gtest/gtest.h>
#include <cmath>
#include <cstdlib>
#include <limits>
#include <set>
#include <string_view>

namespace {
    // Independent expression of the Java chunk tracking bytecode (non-prefetch path).
    bool Reference(int dx, int dz, int radius) {
        const auto a = std::max(0, std::abs(dx) - 1), b = std::max(0, std::abs(dz) - 1);
        const auto minOffset = std::min(a, b), maxOffset = std::max(a, b);
        return minOffset * minOffset + maxOffset * maxOffset < radius * radius;
    }
}
TEST(JavaWorldParity, LoadsTheSameChunks) {
    using namespace perlin;
    using K = FoliageTintKind;
    for (int r = 2; r <= 128; ++r) {
        for (int dz = -r - 2; dz <= r + 2; ++dz)
            for (int dx = -r - 2; dx <= r + 2; ++dx) {
                const bool ref = Reference(dx, dz, r),
                           actual = InJavaViewDistance(-137, 219, -137 + dx, 219 + dz, r);
                EXPECT_EQ(ref, actual) << "Java footprint mismatch";
                EXPECT_TRUE(!actual || InJavaViewDistance(-137, 219, -137 + dx, 219 + dz, r, 2))
                    << "prefetch misses visible chunk";
            }
    }
}

TEST(JavaWorldParity, ViewDistance) {
    using namespace perlin;
    using K = FoliageTintKind;
    EXPECT_EQ(EffectiveViewDistance(32, 6), 6) << "server/local distance cap";
    EXPECT_EQ(EffectiveViewDistance(4, 8), 4);
    EXPECT_EQ(EffectiveViewDistance(16, 0), 16);
    EXPECT_EQ(EffectiveViewDistance(0, 0), 2) << "distance bounds";
    EXPECT_EQ(EffectiveViewDistance(999, 0), 128);
    EXPECT_FALSE(
        InJavaViewDistance(std::numeric_limits<int>::min(), 0, std::numeric_limits<int>::max(), 0, 128))
        << "overflow on world bounds";
    EXPECT_FALSE(InJavaViewDistance(0, 0, 0, 0, 0)) << "zero radius";
    EXPECT_EQ(JavaFoliageKind("minecraft:spruce_leaves"), K::Evergreen) << "spruce registration";
    EXPECT_EQ(JavaFoliageKind("minecraft:birch_leaves"), K::Birch) << "birch registration";
    for (auto name : {"minecraft:oak_leaves", "minecraft:acacia_leaves", "minecraft:jungle_leaves",
                      "minecraft:dark_oak_leaves", "minecraft:mangrove_leaves", "minecraft:vine"})
        EXPECT_EQ(JavaFoliageKind(name), K::Biome) << "biome foliage registration";
    for (auto name :
         {"minecraft:cherry_leaves", "minecraft:azalea_leaves", "minecraft:azalea_leaves_flowered",
          "minecraft:pale_oak_leaves", "minecraft:cave_vines", "minecraft:twisting_vines"})
        EXPECT_EQ(JavaFoliageKind(name), K::Untinted) << "untinted foliage registration";
    EXPECT_EQ(JavaFoliageKind("custom:oak_leaves"), K::Other) << "custom or dry registration";
    EXPECT_EQ(JavaFoliageKind("minecraft:leaf_litter"), K::Dry);
    EXPECT_EQ(JavaFoliageFallback(K::Evergreen, "swamp"), TintRgb(0x619961)) << "spruce tint";
    EXPECT_EQ(JavaFoliageFallback(K::Birch, "plains"), TintRgb(0x80a755));
    EXPECT_EQ(JavaFoliageFallback(K::Biome, "minecraft:plains"), TintRgb(0x77ab2f));
    EXPECT_EQ(JavaFoliageFallback(K::Biome, "minecraft:swampland"), TintRgb(0x6a7039)) << "swamp tint alias";
    EXPECT_EQ(JavaFoliageFallback(K::Biome, "minecraft:mangrove_swamp"), TintRgb(0x8db127));
    EXPECT_EQ(JavaFoliageFallback(K::Biome, "pale_garden"), TintRgb(0x878d76));
    EXPECT_EQ(JavaFoliageFallback(K::Dry, "plains"), TintRgb(0xa37546));
    EXPECT_EQ(JavaFoliageFallback(K::Untinted, "plains"), TintRgb(0xffffff)) << "untinted white";
    EXPECT_EQ(JavaFoliageFallback(K::Biome, "unknown:biome"), TintRgb(0x77ab2f)) << "not-ready fallback";
}

TEST(JavaWorldParity, FoliageColors) {
    using namespace perlin;
    std::set<std::string_view> names;
    for (const auto& e : kJavaFoliageBiomes) {
        EXPECT_TRUE(names.insert(e.biome).second) << "duplicate biome";
        EXPECT_EQ(JavaFoliageBiome(e.biome), &e) << "lookup roundtrip";
        EXPECT_LE(e.foliage, 0xffffff) << "RGB range";
        EXPECT_LE(e.dry, 0xffffff);
    }
    EXPECT_EQ(names.size(), 67) << "reference row count";
}
