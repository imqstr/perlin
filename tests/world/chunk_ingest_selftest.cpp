#include "world/level/chunk/ChunkCodec.hpp"
#include "world/level/Level.hpp"
#include "world/level/chunk/ChunkLoadOrder.hpp"

#include <gtest/gtest.h>
#include <algorithm>
#include <array>
#include <cstdint>
#include <cstdio>
#include <limits>

namespace {
    using namespace perlin;

    // The old algorithm is retained only in this differential correctness probe.
    bool Reference(const PaletteStorage& storage, ChunkCodec::CellIndices& out) {
        if (storage.palette.empty())
            return false;
        if (storage.bitsPerBlock == 0) {
            out.fill(0);
            return true;
        }
        const auto bits = static_cast<unsigned>(storage.bitsPerBlock);
        const unsigned perWord = 32 / bits;
        const uint32_t mask = (1u << bits) - 1;
        if (storage.words.size() < (kCells + perWord - 1) / perWord)
            return false;
        for (unsigned cell = 0; cell < kCells; ++cell) {
            const uint32_t index = (storage.words[cell / perWord] >> ((cell % perWord) * bits)) & mask;
            if (index >= storage.palette.size())
                return false;
            out[cell] = static_cast<uint16_t>(index);
        }
        return true;
    }

    void Compare(const PaletteStorage& storage, const char* description) {
        ChunkCodec::CellIndices expected, actual;
        expected.fill(0xabcd);
        actual = expected;
        const bool expectedResult = Reference(storage, expected);
        const bool actualResult = ChunkCodec::ExpandIndices(storage, actual);
        EXPECT_EQ(actualResult, expectedResult) << description;
        EXPECT_EQ(actual, expected) << description;
    }

    TEST(ChunkIngest, PaletteWidensAfter256Ids) {
        std::array<uint16_t, kCells> cells{}, restored{};
        for (size_t i = 0; i < cells.size(); ++i)
            cells[i] = static_cast<uint16_t>(i % 255);
        cells[4089] = cells[4090] = cells[4095] = UINT16_MAX;

        Cells16 storage;
        storage.Load(cells.data());
        storage.CopyOut(0, kCells, restored.data());
        EXPECT_EQ(restored, cells) << "a repeated 256th ID in the final group still fits in byte indices";
        EXPECT_LT(storage.Bytes(), sizeof(cells));

        cells.back() = 256;
        storage.Load(cells.data());
        storage.CopyOut(0, kCells, restored.data());
        EXPECT_EQ(restored, cells)
            << "a 257th ID in the final cell preserves the entire section in wide storage";
        EXPECT_EQ(storage.Bytes(), sizeof(cells));

        cells.fill(UINT16_MAX);
        cells.back() = 0;
        storage.Load(cells.data());
        storage.CopyOut(0, kCells, restored.data());
        EXPECT_EQ(restored, cells) << "loading after widening starts with a clean palette";
        EXPECT_LT(storage.Bytes(), sizeof(cells));
    }

    TEST(ChunkIngest, EqualJavaSectionsAreStoredOnce) {
        Level level;
        for (const int cx : {0, 1}) {
            level.EnsureChunk(cx, 0);
            JavaChunkStates states;
            JavaChunkLight light;
            auto ground = std::make_shared<JavaChunkStates::Section>();
            ground->fill(16);
            states.sections[4] = std::move(ground);
            auto day = std::make_shared<std::array<uint8_t, 4096>>();
            day->fill(0xF0);
            light.sections[4] = std::move(day);
            std::array<Level::JavaColumnSection, 1> sections;
            sections[0].y = 4;
            ASSERT_TRUE(level.SetJavaColumn(cx, 0, sections, std::move(states), std::move(light), 1u << 4,
                                            true, level.CaptureChunkWriteTarget(cx, 0)));
        }
        EXPECT_EQ(level.JavaStatesSnapshot(0, 0)->sections[4], level.JavaStatesSnapshot(1, 0)->sections[4]);
        EXPECT_EQ(level.JavaLightSnapshot(0, 0).sections[4], level.JavaLightSnapshot(1, 0).sections[4]);

        level.SetJavaBlock(3, 70, 5, 7, 32);
        EXPECT_EQ(level.GetJavaBlock(3, 70, 5), 32);
        EXPECT_EQ(level.GetJavaBlock(19, 70, 5), 16);
    }

    TEST(ChunkIngest, PreparedSectionsCommitOnce) {
        using Cells = std::array<uint16_t, kCells>;
        Cells cells{}, liquid{};
        std::array<uint8_t, kCells> biomes{};
        Level level;
        level.EnsureChunk(-2, 3);
        for (int cell = 0; cell < kCells; ++cell) {
            cells[static_cast<size_t>(cell)] = static_cast<uint16_t>(1 + (cell * 17) % 301);
            liquid[static_cast<size_t>(cell)] = cell % 13 == 0 ? 901 : 0;
            biomes[static_cast<size_t>(cell)] = static_cast<uint8_t>(cell % 251);
        }
        level.SetBiomeSubChunk(-2, 3, -4, biomes.data());
        auto prepared = SectionBlocks::FromWire(cells.data(), liquid.data());
        EXPECT_EQ(level.GetBlock(-32, -64, 48), 0) << "preparation does not mutate the live world";
        EXPECT_TRUE(
            level.SetPreparedSubChunk(-2, 3, -4, std::move(prepared), level.CaptureChunkWriteTarget(-2, 3)))
            << "prepared nonuniform block and liquid storage commits";
        SCOPED_TRACE("all 4096 network-order cells transpose correctly and preserve existing biomes");

        for (int x = 0; x < 16; ++x)
            for (int z = 0; z < 16; ++z)
                for (int y = 0; y < 16; ++y) {
                    const size_t cell = static_cast<size_t>(x * 256 + z * 16 + y);
                    EXPECT_EQ(level.GetBlock(-32 + x, -64 + y, 48 + z), cells[cell]);
                    EXPECT_EQ(level.GetLiquid(-32 + x, -64 + y, 48 + z), liquid[cell]);
                    EXPECT_EQ(level.GetBiome(-32 + x, -64 + y, 48 + z), biomes[cell]);
                }

        std::vector<DirtyChunk> dirty;
        level.DrainDirty(dirty);
        ASSERT_EQ(dirty.size(), 1) << "biome and block updates deduplicate the dirty column";
        const uint64_t changes = level.changeCounter;
        const uint64_t version = dirty.empty() ? 0 : dirty.front().version;
        const uint64_t border = dirty.empty() ? 0 : dirty.front().borderVersion;
        prepared = SectionBlocks::FromWire(cells.data(), liquid.data());
        EXPECT_TRUE(
            level.SetPreparedSubChunk(-2, 3, -4, std::move(prepared), level.CaptureChunkWriteTarget(-2, 3)))
            << "an identical prepared section is accepted";
        dirty.clear();
        level.DrainDirty(dirty);
        EXPECT_TRUE(dirty.empty()) << "identical prepared data does not bump counters or dirty the column";
        EXPECT_EQ(level.changeCounter, changes);

        cells.fill(37);
        prepared = SectionBlocks::FromWire(cells.data());
        EXPECT_TRUE(
            level.SetPreparedSubChunk(-2, 3, -4, std::move(prepared), level.CaptureChunkWriteTarget(-2, 3)))
            << "uniform replacement removes the former extra liquid layer";
        level.DrainDirty(dirty);
        ASSERT_EQ(dirty.size(), 1)
            << "one changed section advances version, border version, and change counter exactly once";
        EXPECT_EQ(dirty.front().version, version + 1);
        EXPECT_EQ(dirty.front().borderVersion, border + 1);
        EXPECT_EQ(level.changeCounter, changes + 1);
        EXPECT_EQ(level.GetBlock(-29, -57, 57), 37)
            << "uniform block replacement retains biomes while clearing absent waterlogging";
        EXPECT_EQ(level.GetLiquid(-32, -64, 48), 0);
        EXPECT_EQ(level.GetBiome(-29, -57, 57), biomes[3 * 256 + 9 * 16 + 7]);

        const auto beforeClear = level.CaptureChunkWriteTarget(-2, 3);
        cells.fill(90);
        prepared = SectionBlocks::FromWire(cells.data());
        level.Clear();
        level.EnsureChunk(-2, 3);
        level.SetBlock(-32, -64, 48, 123);
        const uint64_t afterClearChanges = level.changeCounter;
        EXPECT_FALSE(level.SetPreparedSubChunk(-2, 3, -4, std::move(prepared), beforeClear))
            << "a section prepared before world reset is rejected under the final commit lock";
        EXPECT_EQ(level.GetBlock(-32, -64, 48), 123)
            << "stale prepared work cannot repopulate or dirty the replacement world";
        EXPECT_EQ(level.changeCounter, afterClearChanges);

        const auto beforeReload = level.CaptureChunkWriteTarget(-2, 3);
        prepared = SectionBlocks::FromWire(cells.data());
        level.RemoveChunk(-2, 3);
        level.EnsureChunk(-2, 3);
        level.SetBlock(-32, -64, 48, 124);
        EXPECT_FALSE(level.SetPreparedSubChunk(-2, 3, -4, std::move(prepared), beforeReload))
            << "remove and recreate at the same coordinate rejects an old chunk incarnation";
        EXPECT_EQ(level.GetBlock(-32, -64, 48), 124);

        const auto beforeTransfer = level.CaptureChunkWriteTarget(-2, 3);
        Level adopted;
        adopted.EnsureChunk(-2, 3);
        const auto adoptedBefore = adopted.CaptureChunkWriteTarget(-2, 3);
        auto oldDestination = SectionBlocks::FromWire(cells.data());
        adopted.TakeFrom(level);
        EXPECT_FALSE(adopted.SetPreparedSubChunk(-2, 3, -4, std::move(oldDestination), adoptedBefore))
            << "adopting a world invalidates work from the destination's previous contents";
        level.EnsureChunk(-2, 3);
        prepared = SectionBlocks::FromWire(cells.data());
        EXPECT_FALSE(level.SetPreparedSubChunk(-2, 3, -4, std::move(prepared), beforeTransfer))
            << "transferring a world also invalidates prepared work on the source";

        Level undo;
        undo.EnableUndo(64u << 20);
        undo.SetEpoch(0);
        undo.EnsureChunk(0, 0);
        cells.fill(41);
        undo.SetSubChunk(0, 0, 0, cells.data(), liquid.data());
        undo.SetEpoch(1);
        cells.fill(42);
        undo.SetSubChunk(0, 0, 0, cells.data());
        const auto beforeRewind = undo.CaptureChunkWriteTarget(0, 0);
        prepared = SectionBlocks::FromWire(cells.data());
        EXPECT_TRUE(undo.RewindTo(1)) << "undo restores the pre-commit blocks and liquid layer";
        EXPECT_EQ(undo.GetBlock(0, 0, 0), 41);
        EXPECT_EQ(undo.GetLiquid(0, 0, 0), 901);
        EXPECT_FALSE(undo.SetPreparedSubChunk(0, 0, 0, std::move(prepared), beforeRewind))
            << "prepared future data cannot leak across a rewind";
        EXPECT_EQ(undo.GetBlock(0, 0, 0), 41);

        Cells16 narrow, wide;
        cells.fill(17);
        narrow.Load(cells.data());
        for (int cell = 0; cell < kCells; ++cell)
            cells[static_cast<size_t>(cell)] = static_cast<uint16_t>(cell % 301);
        wide.Load(cells.data());
        for (int cell = 0; cell < kCells; ++cell)
            wide.Set(cell, 17);
        EXPECT_TRUE(narrow.Equals(wide))
            << "prepared equality compares values across narrow and wide storage representations";
        EXPECT_TRUE(wide.Equals(narrow));
        narrow.Set(13, 19);
        narrow.Set(13, 17);
        EXPECT_TRUE(narrow.Equals(wide)) << "unused palette entries do not make equal cell values different";
        wide.Set(4095, 18);
        EXPECT_FALSE(narrow.Equals(wide)) << "the final cell participates in prepared equality";
    }

    TEST(ChunkIngest, LateRepliesDoNotOverwriteNewerOnes) {
        ChunkLoadOrder order;
        order.Synchronize(7);
        const auto column = order.BeginColumn(3, -4);
        const auto oldBlob = order.BeginSlot(3, -2, -4);
        const auto newerDirect = order.BeginSlot(3, -2, -4);
        EXPECT_FALSE(order.CurrentSlot(oldBlob))
            << "a late blob completion cannot overwrite a newer direct reply for the same section";
        EXPECT_TRUE(order.CurrentSlot(newerDirect));
        EXPECT_TRUE(order.CurrentColumn(column))
            << "an older cached column may fill untouched sections without erasing newer section data";
        EXPECT_FALSE(order.MayWriteSection(column, -2));
        EXPECT_TRUE(order.MayWriteSection(column, -1));
        const auto otherSlot = order.BeginSlot(3, -1, -4);
        EXPECT_TRUE(order.CurrentSlot(newerDirect)) << "independent sections do not cancel one another";
        EXPECT_TRUE(order.CurrentSlot(otherSlot));
        order.RecordSectionWrite(newerDirect, 4);
        EXPECT_FALSE(order.MayWriteSection(column, 4))
            << "a payload Y override stamps its actual destination against an older cached column";
        const auto replacement = order.BeginColumn(3, -4);
        EXPECT_FALSE(order.CurrentColumn(column))
            << "whole-column replacement invalidates all pending old section and column blobs";
        EXPECT_FALSE(order.CurrentSlot(otherSlot));
        EXPECT_TRUE(order.CurrentColumn(replacement));
        const auto beforeUnload = order.BeginSlot(3, 0, -4);
        order.ForgetColumn(3, -4);
        order.BeginColumn(3, -4);
        EXPECT_FALSE(order.CurrentSlot(beforeUnload))
            << "unload and reload cannot revive a pending old section";
        const auto beforeReset = order.BeginSlot(3, 0, -4);
        order.Synchronize(8);
        order.BeginColumn(3, -4);
        order.BeginSlot(3, 0, -4);
        EXPECT_FALSE(order.CurrentSlot(beforeReset))
            << "world-generation changes invalidate every deferred ticket";
    }
}

TEST(ChunkIngest, LevelKnowsIfItHasBlocks) {
    // The world a proxy sends the player through has columns, but only air in them.
    Level level;
    EXPECT_FALSE(level.HasBlocks()) << "a level without columns has no blocks";
    std::array<uint16_t, kCells> cells{};
    level.EnsureChunk(0, 0);
    level.EnsureChunk(-1, 0);
    level.SetSubChunk(0, 0, 0, cells.data());
    EXPECT_FALSE(level.HasBlocks()) << "columns of air have no blocks";
    cells[cells.size() / 2] = 7;
    level.SetSubChunk(-1, 0, 3, cells.data());
    EXPECT_TRUE(level.HasBlocks()) << "one block in any column counts";
    level.Clear();
    EXPECT_FALSE(level.HasBlocks()) << "a cleared level has no blocks";
}

TEST(ChunkIngest, UniformBiomes) {
    ChunkCodec::BiomeCells biomes{};
    size_t used = 0;
    const uint8_t high[] = {1, 0x80, 4, 0xff};
    EXPECT_TRUE(ChunkCodec::ParseBiomeStorage(high, sizeof(high), used, biomes, false))
        << "uniform biome above 255 uses plains and leaves the next header";
    EXPECT_EQ(used, 3);
    EXPECT_EQ(biomes.front(), 1);
    EXPECT_EQ(biomes.back(), 1);
    EXPECT_FALSE(ChunkCodec::ParseBiomeStorage(high, 2, used, biomes, true))
        << "truncated uniform biome preserves previous cells";
    EXPECT_EQ(used, 0);
    EXPECT_EQ(biomes.front(), 1);
    EXPECT_EQ(biomes.back(), 1);
    const uint8_t negative[] = {1, 1};
    EXPECT_TRUE(ChunkCodec::ParseBiomeStorage(negative, sizeof(negative), used, biomes, false))
        << "negative uniform biome is clamped to zero";
    EXPECT_EQ(used, 2);
    EXPECT_EQ(biomes.front(), 0);
    EXPECT_EQ(biomes.back(), 0);
}

TEST(ChunkIngest, EmptyAndUniformPalettes) {
    PaletteStorage uniform;
    ChunkCodec::CellIndices out;
    out.fill(0xabcd);
    EXPECT_FALSE(ChunkCodec::ExpandIndices(uniform, out))
        << "empty palette is rejected without output writes";
    EXPECT_EQ(out.front(), 0xabcd);
    uniform.palette = {73};
    Compare(uniform, "zero-bit storage expands to index zero");
}

TEST(ChunkIngest, EveryPackingWidth) {
    ChunkCodec::CellIndices out;

    for (const int bits : {1, 2, 3, 4, 5, 6, 8, 16}) {
        const unsigned perWord = 32u / static_cast<unsigned>(bits);
        const uint32_t mask = (1u << bits) - 1;
        for (unsigned seed = 0; seed < 16; ++seed) {
            PaletteStorage storage;
            storage.bitsPerBlock = bits;
            const unsigned maxPalette = std::min(4096u, mask + 1);
            const unsigned paletteSize = seed == 0 ? maxPalette : 1 + (seed * 101) % maxPalette;
            storage.palette.resize(paletteSize);
            storage.words.assign((kCells + perWord - 1) / perWord, UINT32_MAX);
            ChunkCodec::CellIndices direct;
            uint32_t random = UINT32_C(0x9e3779b9) ^ seed;
            for (unsigned cell = 0; cell < kCells; ++cell) {
                random ^= random << 13;
                random ^= random >> 17;
                random ^= random << 5;
                const uint32_t index = random % paletteSize;
                direct[cell] = static_cast<uint16_t>(index);
                const unsigned shift = (cell % perWord) * static_cast<unsigned>(bits);
                auto& word = storage.words[cell / perWord];
                word = (word & ~(mask << shift)) | (index << shift);
            }
            EXPECT_TRUE(ChunkCodec::ExpandIndices(storage, out))
                << "every supported packing width preserves literal indices and ignores word padding";
            EXPECT_EQ(out, direct);
            Compare(storage, "valid random storage matches old decoder exactly");
            storage.words.push_back(UINT32_MAX);
            Compare(storage, "extra words are ignored");
            storage.words.pop_back();
            if (paletteSize <= mask) {
                for (const unsigned cell : {0u, 2048u, 4095u}) {
                    const unsigned wordIndex = cell / perWord;
                    const unsigned shift = (cell % perWord) * static_cast<unsigned>(bits);
                    const uint32_t saved = storage.words[wordIndex];
                    storage.words[wordIndex] = (saved & ~(mask << shift)) | (mask << shift);
                    Compare(storage,
                            "invalid palette index rejects at the same cell with the same output prefix");
                    storage.words[wordIndex] = saved;
                }
            }
            storage.words.pop_back();
            Compare(storage, "truncated packed words reject before output writes");
        }
    }
}

TEST(ChunkIngest, RejectsUnknownWidths) {
    ChunkCodec::CellIndices out;
    for (const int bits :
         {-1, 7, 9, 15, 17, 31, 32, 33, std::numeric_limits<int>::min(), std::numeric_limits<int>::max()}) {
        PaletteStorage storage;
        storage.bitsPerBlock = bits;
        storage.palette = {1};
        storage.words.resize(4096);
        out.fill(0xabcd);
        EXPECT_FALSE(ChunkCodec::ExpandIndices(storage, out))
            << "unsupported packing widths reject without shifts or divisions";
        EXPECT_EQ(out.front(), 0xabcd);
    }
}
