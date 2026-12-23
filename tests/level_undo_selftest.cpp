#ifdef NDEBUG
#undef NDEBUG
#endif
#include <cassert>
#include <mutex>
#include <cstdio>
#include <vector>
#include <thread>
#include "world/level/Level.hpp"
using namespace perlin;
int main() {
    {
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
        if (!level.DrainDirty(batch, false, 2) || batch.size() != 2 || !batch[0].localBreak ||
            !batch[1].localBreak || batch[0].pos.x != 1 || batch[1].pos.x != -1)
            return 1;
        level.SetBlock(-1, 70, 0, 4);
        level.DrainDirty(batch);
        if (batch.size() != 303 || batch.back().localBreak || batch.back().pos.x != -1)
            return 1;
        for (int i = 2; i < 302; ++i)
            if (batch[i].localBreak || batch[i].pos.x != i)
                return 1;
    }
    {
        Level stream;
        for (int i = 0; i < 300; ++i)
            stream.EnsureChunk(i, 0);
        std::vector<DirtyChunk> batch;
        bool ok = false;
        {
            std::unique_lock writer(stream.mutex);
            std::thread render([&] {
                for (int frame = 0; frame < 16; ++frame)
                    if (stream.DrainDirty(batch, false, 32))
                        ok = true;
            });
            render.join();
            if (ok || !batch.empty())
                return 1;
        }
        {
            std::shared_lock meshReader(stream.mutex);
            std::thread render([&] {
                ok = stream.DrainDirty(batch, false, 32);
            });
            render.join();
        }
        if (!ok || batch.size() != 32)
            return 1;
        stream.SetBlock(0, 70, 0, 4);
        while (batch.size() < 301) {
            const auto before = batch.size();
            if (!stream.DrainDirty(batch, false, 32) || batch.size() == before || batch.size() > before + 32)
                return 1;
        }
        if (batch.size() != 301 || batch.back().pos.x != 0)
            return 1;
        for (int i = 0; i < 300; ++i)
            if (batch[i].pos.x != i || !batch[i].exists)
                return 1;
    }
    {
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
                    if (ids[i++] != level.GetBiome(x, 64, z))
                        return 1;
        }
    }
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
    assert(lv.GetBlock(1, 70, 1) == 7 && !lv.HasChunk(1, 0) && lv.HasChunk(2, 0));
    assert(lv.RewindTo(3));
    assert(lv.GetBlock(1, 70, 1) == 6);
    assert(lv.RewindTo(2));
    assert(lv.HasChunk(1, 0) && lv.HasChunk(2, 0) && lv.GetBlock(17, 70, 1) == 9 &&
           lv.GetBlock(33, 10, 3) == 4);
    assert(lv.RewindTo(1));
    assert(lv.GetBlock(1, 70, 1) == 5 && lv.GetBlock(17, 70, 1) == 0);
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
            if (drained || !d1.empty())
                return 1;
        }
        if (!l2.DrainDirty(d1) || d1.empty())
            return 1;
        l2.SetEpoch(1);
        l2.SetSubChunk(0, 0, 4, cells.data());
        std::vector<DirtyChunk> d2;
        l2.DrainDirty(d2);
        assert(d2.empty());
    }
    lv.SetBlock(1, 70, 1, 8);
    lv.SetEpoch(2);
    lv.SetBlock(1, 70, 1, 3);
    assert(lv.RewindTo(2) && lv.GetBlock(1, 70, 1) == 8);
    Level other;
    other.TakeFrom(lv);
    assert(other.GetBlock(1, 70, 1) == 8 && !lv.HasChunk(0, 0));
    assert(other.RewindTo(1) && other.GetBlock(1, 70, 1) == 5);
    {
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
        assert(before.RewindTo(1));
        after.TakeFrom(before);
        drawn.clear();
        after.DrainDirty(drawn);
        assert(drawn.size() == 1 && drawn[0].exists && (drawn[0].pos == ChunkPos{0, 0}));
        after.SetBlock(1, 70, 1, 5);
        drawn.clear();
        after.DrainDirty(drawn);
        assert(drawn.size() == 1);
    }
    {
        Level travelled;
        travelled.EnableUndo(64u << 20);
        travelled.SetEpoch(3);
        travelled.Clear(); // joining: there was no world yet
        assert(travelled.CanRewindTo(3));
        travelled.EnsureChunk(0, 0);
        travelled.Clear(); // another dimension
        travelled.EnsureChunk(0, 0);
        assert(!travelled.CanRewindTo(3) && travelled.CanRewindTo(4));
    }
    Level limitedLevel;
    limitedLevel.EnableUndo(1);
    limitedLevel.SetEpoch(0);
    limitedLevel.EnsureChunk(0, 0);
    limitedLevel.SetBlock(1, 5, 1, 1);
    limitedLevel.SetEpoch(1);
    limitedLevel.SetBlock(1, 5, 1, 2);
    limitedLevel.SetEpoch(2);
    limitedLevel.SetBlock(1, 5, 1, 3);
    assert(!limitedLevel.CanRewindTo(0));
    std::puts("level_undo_selftest ok");
}
