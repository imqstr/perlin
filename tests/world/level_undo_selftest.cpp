#include <gtest/gtest.h>
#include <mutex>
#include <vector>
#include <thread>
#include "world/level/Level.hpp"
#include "world/level/NearbyBlocks.hpp"
using namespace perlin;
TEST(LevelUndo, DrainsDirtyChunksInBatches) {
    Level level;
    level.EnsureChunk(-1, 0);
    level.EnsureChunk(1, 0);
    level.SetBlock(-1, 70, 0, 4);
    level.SetBlock(16, 70, 0, 4);
    std::vector<DirtyChunk> batch;
    level.DrainDirty(batch);
    batch.clear();
    for (int i = 2; i < 302; ++i)
        level.EnsureChunk(i, 0);
    level.SetBlock(-1, 70, 0, 0);
    level.SetBlock(16, 70, 0, 0);
    level.PrioritizeBreak(-1, 0);
    level.PrioritizeBreak(16, 0);
    level.PrioritizeBreak(-1, 0);
    EXPECT_TRUE(level.DrainDirty(batch, false, 2));
    ASSERT_EQ(batch.size(), 2);
    EXPECT_TRUE(batch[0].localBreak);
    EXPECT_TRUE(batch[1].localBreak);
    EXPECT_EQ(batch[0].pos.x, 1);
    EXPECT_EQ(batch[1].pos.x, -1);
    level.SetBlock(-1, 70, 0, 4);
    level.DrainDirty(batch);
    ASSERT_EQ(batch.size(), 303);
    EXPECT_FALSE(batch.back().localBreak);
    EXPECT_EQ(batch.back().pos.x, -1);
    for (int i = 2; i < 302; ++i) {
        ASSERT_FALSE(batch[i].localBreak);
        ASSERT_EQ(batch[i].pos.x, i);
    }
}

TEST(LevelUndo, DrainingNeverWaits) {
    Level stream;
    for (int i = 0; i < 300; ++i)
        stream.EnsureChunk(i, 0);
    std::vector<DirtyChunk> batch;
    bool ok = false;
    {
        std::unique_lock writer(stream.mutex);
        std::thread render([&] {
            for (int frame = 0; frame < 16; ++frame)
                EXPECT_FALSE(stream.DrainDirty(batch, false, 32));
        });
        render.join();
        EXPECT_FALSE(ok);
        EXPECT_TRUE(batch.empty());
    }
    {
        std::shared_lock meshReader(stream.mutex);
        std::thread render([&] {
            ok = stream.DrainDirty(batch, false, 32);
        });
        render.join();
    }
    EXPECT_TRUE(ok);
    ASSERT_EQ(batch.size(), 32);
    stream.SetBlock(0, 70, 0, 4);
    while (batch.size() < 301) {
        const auto before = batch.size();
        ASSERT_TRUE(stream.DrainDirty(batch, false, 32));
        ASSERT_NE(batch.size(), before);
        ASSERT_LE(batch.size(), before + 32);
    }
    ASSERT_EQ(batch.size(), 301);
    EXPECT_EQ(batch.back().pos.x, 0);
    for (int i = 0; i < 300; ++i) {
        ASSERT_EQ(batch[i].pos.x, i);
        ASSERT_TRUE(batch[i].exists);
    }
}

TEST(LevelUndo, NearChunksDrainFirst) {
    Level level;
    for (int z = -1; z <= 0; ++z)
        for (int x = -1; x <= 0; ++x) {
            level.EnsureChunk(x, z);
            std::array<uint8_t, 4096> cells;
            cells.fill(static_cast<uint8_t>(10 + 2 * x + z));
            level.SetBiomeSubChunk(x, z, 4, cells.data());
        }
    for (int center : {-17, -1, 0, 1, 15, 16}) {
        const auto ids = level.BiomeNeighborhood(center, 64, center);
        size_t i = 0;
        for (int z = center - 2; z <= center + 2; ++z)
            for (int x = center - 2; x <= center + 2; ++x)
                ASSERT_EQ(ids[i++], level.GetBiome(x, 64, z));
    }
}

TEST(LevelUndo, RewindsAndTravels) {
    Level lv;
    lv.EnableUndo(64u << 20);
    lv.SetEpoch(0);
    lv.EnsureChunk(0, 0);
    lv.EnsureChunk(1, 0);
    lv.SetBlock(1, 70, 1, 5);
    lv.SetEpoch(1);
    lv.SetBlock(1, 70, 1, 6);
    lv.SetBlock(17, 70, 1, 9);
    lv.SetEpoch(2);
    lv.RemoveChunk(1, 0);
    lv.EnsureChunk(2, 0);
    lv.SetBlock(33, 10, 3, 4);
    lv.SetEpoch(3);
    lv.SetBlock(1, 70, 1, 7);
    EXPECT_EQ(lv.GetBlock(1, 70, 1), 7);
    EXPECT_FALSE(lv.HasChunk(1, 0));
    EXPECT_TRUE(lv.HasChunk(2, 0));
    EXPECT_TRUE(lv.RewindTo(3));
    EXPECT_EQ(lv.GetBlock(1, 70, 1), 6);
    EXPECT_TRUE(lv.RewindTo(2));
    EXPECT_TRUE(lv.HasChunk(1, 0));
    EXPECT_TRUE(lv.HasChunk(2, 0));
    EXPECT_EQ(lv.GetBlock(17, 70, 1), 9);
    EXPECT_EQ(lv.GetBlock(33, 10, 3), 4);
    EXPECT_TRUE(lv.RewindTo(1));
    EXPECT_EQ(lv.GetBlock(1, 70, 1), 5);
    EXPECT_EQ(lv.GetBlock(17, 70, 1), 0);
}

TEST(LevelUndo, SubChunksAndEpochsAreUndone) {
    {
        Level l2;
        l2.EnableUndo(64u << 20);
        l2.SetEpoch(0);
        l2.EnsureChunk(0, 0);
        std::vector<uint16_t> cells(4096, 3);
        l2.SetSubChunk(0, 0, 4, cells.data());
        std::vector<DirtyChunk> d1;
        {
            // Hold the world lock on another thread relative to the reader.
            // A failed try must leave the entry queued for the next frame.
            std::lock_guard held(l2.mutex);
            bool drained = true;
            std::thread reader([&] {
                drained = l2.DrainDirty(d1, false);
            });
            reader.join();
            EXPECT_FALSE(drained);
            EXPECT_TRUE(d1.empty());
        }
        EXPECT_TRUE(l2.DrainDirty(d1));
        EXPECT_FALSE(d1.empty());
        l2.SetEpoch(1);
        l2.SetSubChunk(0, 0, 4, cells.data());
        std::vector<DirtyChunk> d2;
        l2.DrainDirty(d2);
        EXPECT_TRUE(d2.empty());
    }
    Level lv;
    lv.EnableUndo(64u << 20);
    lv.SetEpoch(0);
    lv.EnsureChunk(0, 0);
    lv.SetBlock(1, 70, 1, 5);
    lv.SetEpoch(1);
    lv.SetBlock(1, 70, 1, 8);
    lv.SetEpoch(2);
    lv.SetBlock(1, 70, 1, 3);
    EXPECT_TRUE(lv.RewindTo(2));
    EXPECT_EQ(lv.GetBlock(1, 70, 1), 8);
    Level other;
    other.TakeFrom(lv);
    EXPECT_EQ(other.GetBlock(1, 70, 1), 8);
    EXPECT_FALSE(lv.HasChunk(0, 0));
    EXPECT_TRUE(other.RewindTo(1));
    EXPECT_EQ(other.GetBlock(1, 70, 1), 5);
}

TEST(LevelUndo, TransferredWorldRedrawsRewoundChunks) {
    // A replay that goes back hands the rewound world to a new session.
    Level before, after;
    before.EnableUndo(64u << 20);
    before.SetEpoch(0);
    before.EnsureChunk(0, 0);
    before.EnsureChunk(1, 0);
    before.SetEpoch(1);
    before.RemoveChunk(0, 0);
    std::vector<DirtyChunk> drawn;
    before.DrainDirty(drawn);
    EXPECT_TRUE(before.RewindTo(1));
    after.TakeFrom(before);
    drawn.clear();
    after.DrainDirty(drawn);
    ASSERT_EQ(drawn.size(), 1);
    EXPECT_TRUE(drawn[0].exists);
    EXPECT_EQ(drawn[0].pos, (ChunkPos{0, 0}));
    after.SetBlock(1, 70, 1, 5);
    drawn.clear();
    after.DrainDirty(drawn);
    EXPECT_EQ(drawn.size(), 1);
}

TEST(LevelUndo, RemovedChunksLimitTheRewind) {
    Level travelled;
    travelled.EnableUndo(64u << 20);
    travelled.SetEpoch(3);
    travelled.Clear(); // joining: there was no world yet
    EXPECT_TRUE(travelled.CanRewindTo(3));
    travelled.EnsureChunk(0, 0);
    travelled.Clear(); // another dimension
    travelled.EnsureChunk(0, 0);
    EXPECT_FALSE(travelled.CanRewindTo(3));
    EXPECT_TRUE(travelled.CanRewindTo(4));
}

TEST(LevelUndo, HistoryHasABudget) {
    Level limitedLevel;
    limitedLevel.EnableUndo(1);
    limitedLevel.SetEpoch(0);
    limitedLevel.EnsureChunk(0, 0);
    limitedLevel.SetBlock(1, 5, 1, 1);
    limitedLevel.SetEpoch(1);
    limitedLevel.SetBlock(1, 5, 1, 2);
    limitedLevel.SetEpoch(2);
    limitedLevel.SetBlock(1, 5, 1, 3);
    EXPECT_FALSE(limitedLevel.CanRewindTo(0));
}

TEST(NearbyBlocks, ReadsWhatTheLevelHolds) {
    Level level;
    for (int cx = -2; cx <= 1; ++cx)
        level.EnsureChunk(cx, 0);
    for (int i = -20; i <= 20; ++i)
        level.SetBlock(i, i, (i + 20) % 16, static_cast<uint16_t>(i + 30));
    for (const int y : {-70, -64, 0, 5, 319, 330}) {
        const NearbyBlocks nearby(level, 3, y, -2);
        for (int z = -17; z <= 14; ++z)
            for (int x = -12; x <= 19; ++x)
                for (int dy = -15; dy <= 16; ++dy)
                    ASSERT_EQ(nearby.Get(x, y + dy, z), level.GetBlock(x, y + dy, z));
    }
}
