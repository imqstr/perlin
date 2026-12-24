#include "world/level/Level.hpp"
#include <gtest/gtest.h>
#include <array>
#include <random>
#include <vector>

using namespace perlin;

TEST(JavaColumnBatch, MatchesSingleBlockWrites) {
    std::mt19937 rng(472340763);
    // Compare native Java Y/Z/X preparation with the historical double transpose,
    // including uniform and >256-ID wide storage cases.
    for (unsigned trial = 0; trial < 128; ++trial) {
        std::array<uint16_t, 4096> native{}, reordered{};
        const unsigned palette = trial % 3 == 0 ? 1 : trial % 3 == 1 ? 16 : 1024;
        for (int y = 0; y < 16; ++y)
            for (int z = 0; z < 16; ++z)
                for (int x = 0; x < 16; ++x) {
                    auto id = static_cast<uint16_t>(rng() % palette);
                    native[(y * 16 + z) * 16 + x] = id;
                    reordered[(x * 16 + z) * 16 + y] = id;
                }
        Chunk reference, optimized;
        reference.SetSection(4, reordered.data());
        optimized.SetSection(4, Chunk::PrepareJavaSection(native.data()));
        for (int y = 0; y < 16; ++y)
            for (int z = 0; z < 16; ++z)
                for (int x = 0; x < 16; ++x)
                    EXPECT_EQ(reference.Get(x, y, z), optimized.Get(x, y, z));
    }
}

TEST(JavaColumnBatch, WritesTheWholeColumn) {
    Level level;
    level.EnsureChunk(-2, 3, true);
    auto target = level.CaptureChunkWriteTarget(-2, 3);
    auto block = std::make_shared<JavaChunkStates::Section>();
    (*block)[(7 * 16 + 9) * 16 + 12] = 85;
    auto biome = std::make_shared<std::array<uint8_t, 4096>>();
    biome->fill(12);
    (*biome)[(12 * 16 + 9) * 16 + 7] = 42;
    auto light = std::make_shared<std::array<uint8_t, 4096>>();
    (*light)[(7 * 16 + 9) * 16 + 12] = 0x9b;
    JavaChunkStates raw;
    raw.sections[1] = block;
    JavaChunkLight lighting;
    lighting.sections[1] = light;
    std::vector<Level::JavaColumnSection> column;
    column.push_back({1, Chunk::PrepareJavaSection(block->data()), biome});
    auto changes = level.changeCounter.load();
    EXPECT_TRUE(level.SetJavaColumn(-2, 3, column, std::move(raw), std::move(lighting), 2, true, target));
    EXPECT_EQ(level.changeCounter, changes + 1);
    EXPECT_FALSE(level.ColumnReady(-2, 3));
    EXPECT_EQ(level.GetBlock(-20, 23, 57), 85);
    EXPECT_EQ(level.GetJavaBlock(-20, 23, 57), 85);
    EXPECT_EQ(level.GetBiome(-20, 23, 57), 42);
    EXPECT_EQ(level.GetJavaLight(-20, 23, 57), 11);
    level.MarkComplete(-2, 3);
    EXPECT_TRUE(level.ColumnReady(-2, 3));
    // An explicitly empty partial section clears its own cells, not its neighbours.
    column.clear();
    column.push_back({2, {}, {}});
    EXPECT_TRUE(level.SetJavaColumn(-2, 3, column, {}, {}, 4, false, target));
    EXPECT_EQ(level.GetBlock(-20, 23, 57), 85);
    EXPECT_EQ(level.GetJavaBlock(-20, 23, 57), 85);
    EXPECT_EQ(level.GetJavaLight(-20, 23, 57), 11);
    EXPECT_EQ(level.GetBiome(-20, 23, 57), 42);
    column.clear();
    column.push_back({1, {}, {}});
    EXPECT_TRUE(level.SetJavaColumn(-2, 3, column, {}, {}, 2, false, target));
    EXPECT_EQ(level.GetBlock(-20, 23, 57), 0);
    EXPECT_EQ(level.GetJavaBlock(-20, 23, 57), 0);
}

TEST(JavaColumnBatch, ModernColumnsStartBelowZero) {
    auto block = std::make_shared<JavaChunkStates::Section>();
    (*block)[(7 * 16 + 9) * 16 + 12] = 85;
    auto biome = std::make_shared<std::array<uint8_t, 4096>>();
    biome->fill(12);
    (*biome)[(12 * 16 + 9) * 16 + 7] = 42;
    auto light = std::make_shared<std::array<uint8_t, 4096>>();
    (*light)[(7 * 16 + 9) * 16 + 12] = 0x9b;
    std::vector<Level::JavaColumnSection> column;
    // 1.20.1 negative sections and wire state remain in their native indexes.
    Level modern;
    modern.EnsureChunk(-2, 3, true);
    auto mt = modern.CaptureChunkWriteTarget(-2, 3);
    JavaChunkStates modernRaw;
    modernRaw.bottom = -4;
    modernRaw.sections[0] = block;
    modernRaw.wireSections[0] = block;
    JavaChunkLight modernLight;
    modernLight.bottom = -4;
    modernLight.authoritative = true;
    modernLight.sections[0] = light;
    column.clear();
    column.push_back({-4, Chunk::PrepareJavaSection(block->data()), biome});
    EXPECT_TRUE(
        modern.SetJavaColumn(-2, 3, column, std::move(modernRaw), std::move(modernLight), 0, true, mt));
    EXPECT_EQ(modern.GetBlock(-20, -57, 57), 85);
    EXPECT_EQ(modern.GetJavaBlock(-20, -57, 57), 85);
    EXPECT_EQ(modern.JavaStatesSnapshot(-2, 3)->WireState(-20, -57, 57), 85);
    EXPECT_EQ(modern.GetJavaLight(-20, -57, 57), 11);
    EXPECT_EQ(modern.GetBiome(-20, -57, 57), 42);
    // Reject malformed and stale prepared batches before modifying any cell.
    column.clear();
    column.push_back({-4, {}, {}});
    column.push_back({-4, {}, {}});
    EXPECT_FALSE(modern.SetJavaColumn(-2, 3, column, {}, {}, 0, true, mt));
    EXPECT_EQ(modern.GetBlock(-20, -57, 57), 85);
    modern.RemoveChunk(-2, 3);
    modern.EnsureChunk(-2, 3, true);
    column.resize(1);
    EXPECT_FALSE(modern.SetJavaColumn(-2, 3, column, {}, {}, 0, true, mt));
    EXPECT_EQ(modern.GetBlock(-20, -57, 57), 0);
}
