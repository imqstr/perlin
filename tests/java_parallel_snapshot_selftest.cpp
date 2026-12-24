#include "network/java/JavaChunks.hpp"
#include "world/level/Level.hpp"
#include "util/ThreadPool.hpp"
#include <gtest/gtest.h>
#include <array>
#include <random>
#include <vector>

TEST(JavaParallelSnapshot, ParallelDecodingMatchesTheReference) {
    using namespace perlin;
    ThreadPool workers(3);
    std::mt19937 random(7843);
    size_t compared = 0;
    for (bool sky : {false, true}) {
        for (uint16_t mask : {uint16_t(1), uint16_t(0x2916), uint16_t(0xffff)}) {
            std::vector<uint8_t> data(java::ColumnBytes(mask, sky, true));
            for (auto& b : data)
                b = static_cast<uint8_t>(random());
            java::Reader in{data};
            std::array<java::DecodedLegacySection, 16> expected{};
            EXPECT_TRUE(java::DecodeColumn(
                in, mask, sky, true,
                [&](int y, const auto& cells) {
                    expected[y].cells = cells;
                },
                [](auto) {},
                [&](int y, const auto& lighting) {
                    expected[y].lighting = lighting;
                }));
            std::vector<java::DecodedLegacySection> actual(std::popcount(mask));
            size_t ordinal = 0;
            for (int y = 0; y < 16; ++y)
                if (mask & (1u << y))
                    actual[ordinal++].y = y;
            workers.ParallelFor(actual.size(), [&](size_t i) {
                EXPECT_TRUE(java::DecodeLegacySection(data, actual.size(), i, sky, actual[i]));
            });
            for (const auto& sec : actual) {
                EXPECT_EQ(sec.cells, expected[sec.y].cells);
                EXPECT_EQ(sec.lighting, expected[sec.y].lighting);
                compared += sec.cells.size() * 2;
            }
            EXPECT_FALSE(java::DecodeLegacySection({}, actual.size(), 0, sky, actual[0]));
        }
    }
}

TEST(JavaParallelSnapshot, CloneKeepsItsBlocks) {
    using namespace perlin;
    Chunk original;
    original.Set(1, 64, 2, 9);
    original.SetLiquid(1, 64, 2, 11);
    std::array<uint8_t, 4096> biomes;
    biomes.fill(23);
    original.SetBiomeSection((64 - Chunk::MIN_Y) / 16, biomes.data());
    auto snapshot = original.Clone();
    original.Set(1, 64, 2, 5);
    original.SetLiquid(1, 64, 2, 0);
    biomes.fill(4);
    original.SetBiomeSection((64 - Chunk::MIN_Y) / 16, biomes.data());
    EXPECT_EQ(snapshot.Get(1, 64, 2), 9);
    EXPECT_EQ(snapshot.GetLiquid(1, 64, 2), 11);
    EXPECT_EQ(snapshot.GetBiome(1, 64, 2), 23);
    EXPECT_EQ(original.Get(1, 64, 2), 5);
    EXPECT_EQ(original.GetLiquid(1, 64, 2), 0);
    EXPECT_EQ(original.GetBiome(1, 64, 2), 4);
    snapshot.Set(1, 64, 2, 88);
    EXPECT_EQ(original.Get(1, 64, 2), 5);
}
