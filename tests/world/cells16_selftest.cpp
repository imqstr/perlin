#include "world/level/Level.hpp"

#include <gtest/gtest.h>
#include <cstdio>
#include <random>
#include <vector>

using namespace perlin;

TEST(Cells, AnyNumberOfIdsRoundTrips) {
    std::mt19937 rng(3);

    for (int distinct : {1, 7, 200, 256, 257, 900}) {
        std::vector<uint16_t> ref(4096);
        for (auto& v : ref)
            v = static_cast<uint16_t>(rng() % distinct * 37);
        Cells16 c;
        c.Load(ref.data());
        SCOPED_TRACE(testing::Message() << distinct << " distinct ids");
        for (int i = 0; i < 4096; i++)
            ASSERT_EQ(c.Get(i), ref[static_cast<size_t>(i)]);
        for (int k = 0; k < 3000; k++) {
            const int cell = static_cast<int>(rng() % 4096);
            const uint16_t v = static_cast<uint16_t>(rng() % 400 * 13);
            c.Set(cell, v);
            ref[static_cast<size_t>(cell)] = v;
        }
        const Cells16 copy = c.Clone();
        std::vector<uint16_t> out(4096);
        copy.CopyOut(0, 4096, out.data());
        EXPECT_EQ(out, ref);
        std::vector<uint16_t> run(16);
        copy.CopyOut(1000, 16, run.data());
        EXPECT_TRUE(std::equal(run.begin(), run.end(), ref.begin() + 1000));
    }
}

TEST(Cells, FlatLayersAreStoredOnce) {
    std::vector<uint16_t> flat(4096);
    for (int i = 0; i < 4096; ++i)
        flat[i] = (i % 16 < 4) ? 1 + (i % 16) % 3 : 0;
    auto layers = SectionBlocks::FromWire(flat.data());
    for (int i = 0; i < 4096; ++i)
        ASSERT_EQ(layers.blocks.Get(i), flat[i / 256]) << "flat layers preserve order";
    EXPECT_TRUE(layers.blocks.AllZero(1024, 3072)) << "flat layers preserve order and nonzero air index";
    flat.back() = 65535;
    layers = SectionBlocks::FromWire(flat.data());
    EXPECT_EQ(layers.blocks.Get(4095), 65535) << "last column difference disables flat storage";
    EXPECT_FALSE(layers.blocks.AllZero(1024, 3072));
}

TEST(Cells, SnapshotsKeepTheirSections) {
    Chunk column;
    column.SetSection(0, SectionBlocks{});
    column.SetSection(1, SectionBlocks{});
    const auto snapshot = column.Clone();
    const int bottom = Chunk::MIN_Y;
    EXPECT_TRUE(column.HasSection(bottom)) << "received air is present";
    EXPECT_FALSE(column.HasSection(bottom + 32));
    column.Set(0, bottom, 0, 7);
    column.SetLiquid(1, bottom, 0, 9);
    std::array<uint8_t, 4096> biomes;
    biomes.fill(8);
    column.SetBiomeSection(1, biomes.data());
    EXPECT_EQ(column.Get(0, bottom, 0), 7)
        << "air sections detach independently on block, liquid and biome writes";
    EXPECT_EQ(column.GetLiquid(1, bottom, 0), 9);
    EXPECT_EQ(column.GetBiome(0, bottom + 16, 0), 8);
    EXPECT_EQ(column.Get(0, bottom + 16, 0), 0);
    EXPECT_EQ(snapshot.Get(0, bottom, 0), 0);
    EXPECT_EQ(snapshot.GetLiquid(1, bottom, 0), 0);
    EXPECT_EQ(snapshot.GetBiome(0, bottom + 16, 0), kDefaultBiome);
}

TEST(Cells, EqualChunksCanBeEditedApart) {
    Level level;
    std::vector<uint16_t> ground(kCells);
    for (int cell = 0; cell < kCells; cell++)
        ground[static_cast<size_t>(cell)] = (cell & 15) < 4 ? 5 : 0;
    std::vector<uint8_t> biomes(kCells, 8);
    const auto load = [&](int cx) {
        level.EnsureChunk(cx, 0, true);
        level.SetSubChunk(cx, 0, -4, ground.data());
        for (int section = -4; section < 20; section++)
            level.SetBiomeSubChunk(cx, 0, section, biomes.data());
        level.MarkComplete(cx, 0);
    };
    for (int cx = 0; cx < 3; cx++)
        load(cx);
    const int bottom = Chunk::MIN_Y;
    level.SetBlock(16, bottom, 0, 7);
    level.SetLiquid(32, bottom + 100, 0, 9);
    biomes.assign(kCells, 3);
    level.SetBiomeSubChunk(0, 0, 0, biomes.data());

    EXPECT_EQ(level.GetBlock(0, bottom, 0), 5);
    EXPECT_EQ(level.GetBlock(16, bottom, 0), 7);
    EXPECT_EQ(level.GetBlock(32, bottom, 0), 5);
    EXPECT_EQ(level.GetLiquid(0, bottom + 100, 0), 0);
    EXPECT_EQ(level.GetLiquid(32, bottom + 100, 0), 9);
    EXPECT_EQ(level.GetBiome(0, 0, 0), 3);
    EXPECT_EQ(level.GetBiome(16, 0, 0), 8);
    level.RemoveChunk(0, 0);
    EXPECT_EQ(level.GetBlock(33, bottom, 0), 5) << "a shared section outlives the other chunk";
}

TEST(Cells, EqualBiomesAreStoredOnce) {
    Chunk column;
    std::array<uint8_t, kCells> biomes;
    for (int cell = 0; cell < kCells; cell++)
        biomes[static_cast<size_t>(cell)] = cell < 2048 ? 3 : 4;
    for (int section = 0; section < 3; section++)
        column.SetBiomeSection(section, biomes.data());
    EXPECT_EQ(column.Section(0)->biomes, column.Section(2)->biomes);

    biomes[5] = 9;
    column.SetBiomeSection(1, biomes.data());
    const int bottom = Chunk::MIN_Y;
    EXPECT_EQ(column.GetBiome(0, bottom + 5, 0), 3);
    EXPECT_EQ(column.GetBiome(0, bottom + 21, 0), 9);
    EXPECT_EQ(column.GetBiome(0, bottom + 37, 0), 3);
    EXPECT_EQ(column.GetBiome(8, bottom + 21, 0), 4);
}

TEST(Cells, ChunkBounds) {
    Chunk column;
    column.SetSection(0, SectionBlocks{});
    column.SetSection(1, SectionBlocks{});
    const auto snapshot = column.Clone();
    const int bottom = Chunk::MIN_Y;
    column.Set(0, bottom, 0, 7);
    column.SetLiquid(1, bottom, 0, 9);
    std::array<uint8_t, 4096> biomes;
    biomes.fill(8);
    column.SetBiomeSection(1, biomes.data());
    int lo = 11, hi = 22;
    EXPECT_FALSE(snapshot.YRange(lo, hi)) << "empty column leaves bounds untouched";
    EXPECT_EQ(lo, 11);
    EXPECT_EQ(hi, 22);
    EXPECT_TRUE(column.YRange(lo, hi)) << "single occupied layer at minimum Y";
    EXPECT_EQ(lo, bottom);
    EXPECT_EQ(hi, bottom);
    const int top = bottom + Chunk::HEIGHT - 1;
    column.Set(15, top, 15, 42);
    EXPECT_TRUE(column.YRange(lo, hi)) << "opposite corners span the full column";
    EXPECT_EQ(lo, bottom);
    EXPECT_EQ(hi, top);
    column.Set(15, top, 15, 0);
    column.Set(0, bottom, 0, 0);
    EXPECT_FALSE(column.YRange(lo, hi))
        << "cleared sections and secondary liquids do not extend block bounds";
    SectionBlocks solid;
    solid.uniform = 42;
    column.SetSection(7, std::move(solid));
    EXPECT_TRUE(column.YRange(lo, hi)) << "uniform section includes both boundary layers";
    EXPECT_EQ(lo, bottom + 112);
    EXPECT_EQ(hi, bottom + 127);
}

TEST(Cells, SmallPalettesUseBytes) {
    Cells16 compactCells;
    std::vector<uint16_t> two(4096, 5);
    two[10] = 9;
    compactCells.Load(two.data());
    EXPECT_LT(compactCells.Bytes(), 4200) << "a section of two ids takes one byte per cell";
    EXPECT_EQ(compactCells.AllZero(0, 4096), false) << "reads after load";
    EXPECT_EQ(compactCells.Get(10), 9);
}
