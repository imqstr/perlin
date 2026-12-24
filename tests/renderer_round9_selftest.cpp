#include "client/systems/renderer/gpu/terrain/TerrainCrossover.hpp"
#include "client/systems/renderer/gpu/device/SubmissionPlanning.hpp"
#include "client/systems/renderer/gpu/terrain/ArenaMaintenancePolicy.hpp"
#include "util/ThreadPool.hpp"
#include <gtest/gtest.h>
#include <algorithm>
#include <array>
#include <atomic>
#include <future>
#include <random>
#include <vector>
using namespace perlin::gpu;

namespace {
    void calibrate(TerrainCrossover& t, const TerrainTimingKey& key, bool baseline, bool altWins) {
        unsigned accepted = 0;
        for (unsigned frame = 0; frame < 60; ++frame) {
            const bool cpu = t.Select(key, true, baseline);
            if (auto s = t.Sample()) {
                // A future readback index that has not yet been issued must be rejected.
                if (s.index == 0)
                    EXPECT_FALSE(t.Observe({{s.generation, 7}, 1, 1}));
                const bool alternate = cpu != baseline;
                const double time = alternate == altWins ? 2.0 : 4.0;
                accepted += t.Observe({s, 1.0, time});
            }
        }
        EXPECT_EQ(accepted, 1);
        EXPECT_EQ(t.ChoiceCpu(), (altWins ? !baseline : baseline));
    }
}
TEST(TerrainTiming, NeedsAClearWinner) {
    for (bool baseline : {false, true}) {
        TerrainCrossover t;
        TerrainTimingKey key{};
        key.sections = 500;
        key.width = 1920;
        key.height = 1080;
        calibrate(t, key, baseline, true);
        for (int n = 0; n < 300; ++n) {
            key.camera[0] += 0.1f;
            ++key.meshEpoch;
            EXPECT_EQ(t.Select(key, true, baseline), !baseline);
            EXPECT_FALSE(t.Sample());
        }
        EXPECT_EQ(t.Select(key, false, baseline), baseline);
        EXPECT_EQ(t.Select(key, true, baseline), !baseline);
        auto other = key;
        other.path = TerrainPath::FixedSlots;
        EXPECT_EQ(t.Select(other, true, baseline), baseline);
        other = key;
        other.width = 1280;
        EXPECT_EQ(t.Select(other, true, baseline), baseline);
        other = key;
        other.sections = 700;
        EXPECT_EQ(t.Select(other, true, baseline), baseline);
        other = key;
        other.rgss = !key.rgss;
        EXPECT_EQ(t.Select(other, true, baseline), baseline);
        for (int n = 0; n < 7300; ++n) {
            key.camera[0] += 1.0f;
            t.Select(key, true, baseline);
        }
        EXPECT_EQ(t.Select(key, true, baseline), baseline);
        calibrate(t, key, baseline, true);
        t.Reset();
        EXPECT_EQ(t.Select(key, true, baseline), baseline);
    }
}
TEST(TerrainUploads, StayInOrder) {
    using Bucket = std::array<uint32_t, 2>;
    std::mt19937 random(9281);
    std::vector<Bucket> previous, device;
    uint64_t baseline = 0, actual = 0;
    for (unsigned trial = 0; trial < 20000; ++trial) {
        auto current = previous;
        if (trial % 9 == 0)
            current.resize(random() % 512);
        for (unsigned i = 0; i < 5 && !current.empty(); ++i) {
            const size_t index = random() % current.size();
            current[index] = {static_cast<uint32_t>(random()), static_cast<uint32_t>(random())};
        }
        if (trial % 127 == 0) {
            previous.clear();
            device.clear();
        }
        device.resize(current.size(), {~0u, ~0u});
        baseline += current.size() * sizeof(Bucket);
        submission::DirtySpans(std::span<const Bucket>(current), std::span<const Bucket>(previous), 8,
                               [&](size_t first, size_t count) {
                                   EXPECT_TRUE(count);
                                   EXPECT_LE(first + count, current.size());
                                   std::copy_n(current.begin() + first, count, device.begin() + first);
                                   actual += count * sizeof(Bucket);
                               });
        EXPECT_EQ(device, current);
        previous = current;
    }
}
TEST(TerrainMemory, Residency) {
    for (size_t count = 1; count <= 64; ++count)
        for (unsigned flags = 0; flags < 16; ++flags) {
            const bool unused = flags & 1, trim = flags & 2;
            const bool pressure = flags & 4, retiring = flags & 8;
            const bool reclaim = TerrainPageReclaimable(unused, count, trim, pressure, retiring);
            if (!unused)
                EXPECT_FALSE(reclaim);
            else if (trim || pressure || retiring || count > 1)
                EXPECT_TRUE(reclaim);
            else
                EXPECT_FALSE(reclaim);
        }
    EXPECT_EQ(TerrainIdleFrames(false, true, 3), 8);
    EXPECT_EQ(TerrainIdleFrames(false, true, 12), 14);
    EXPECT_EQ(TerrainIdleFrames(false, false, 3), 600);
}
TEST(ThreadPoolBatches, NestedLoopsFinish) {
    perlin::ThreadPool pool(4);
    for (unsigned round = 0; round < 200; ++round) {
        std::array<std::atomic<unsigned>, 257> visits{};
        pool.ParallelFor(visits.size(), [&](size_t i) {
            ++visits[i];
        });
        for (const auto& v : visits)
            EXPECT_EQ(v.load(), 1);
    }
    std::promise<void> done;
    pool.Submit([&] {
        unsigned sum = 0;
        pool.ParallelFor(100, [&](size_t) {
            ++sum;
        });
        EXPECT_EQ(sum, 100);
        done.set_value();
    });
    done.get_future().wait();
}
