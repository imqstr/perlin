#include "client/systems/renderer/gpu/terrain/TerrainIndexPattern.hpp"

#include <gtest/gtest.h>
#include <array>
#include <cstddef>
#include <cstdint>
#include <cstring>
#include <random>
#include <span>

using namespace perlin::gpu;

namespace {
    constexpr std::array<uint32_t, 6> pattern{0, 1, 2, 0, 2, 3};
    struct IndexRun {
        uint32_t page, first, count;
    };

    constexpr uint32_t es32 = (3u << 22) | (2u << 12);
    static_assert(LocalGlesTerrainRun(es32, 1, 600000, kLocalIndexCount));
    static_assert(!LocalGlesTerrainRun(0, 1, 0, 6));
    static_assert(!LocalGlesTerrainRun(es32 - 1, 1, 0, 6));
    static_assert(!LocalGlesTerrainRun(es32, 2, 0, 6));
    static_assert(!LocalGlesTerrainRun(es32, 1, 0, kLocalIndexCount + 6));
    static_assert(!LocalGlesTerrainRun(es32, 1, 1, 6));

    TEST(CpuTerrainIndices, RunLimits) {
        EXPECT_FALSE(CanUseLocalCpuRun(1, 6));
        EXPECT_FALSE(CanUseLocalCpuRun(0, 0));
        EXPECT_FALSE(CanUseLocalCpuRun(0, 7));
        EXPECT_FALSE(CanUseLocalCpuRun(0, kLocalIndexCount + 6));
        EXPECT_FALSE(CanUseLocalCpuRun(UINT32_MAX - 3, 12));
        EXPECT_TRUE(CanUseLocalCpuRun(0, kLocalIndexCount));
        EXPECT_TRUE(BatchCpuTerrainRuns(4, true, true, 4));
        EXPECT_FALSE(BatchCpuTerrainRuns(3, true, true, 4));
        EXPECT_FALSE(BatchCpuTerrainRuns(4, true, true, 3));
        EXPECT_FALSE(BatchCpuTerrainRuns(5, false, false, 10));
        EXPECT_TRUE(BatchCpuTerrainRuns(2, true, false, 2));
    }

    TEST(CpuTerrainIndices, LocalRunsMatchTheGlobalIndices) {
        std::mt19937 rng(74);
        for (unsigned i = 0; i < 100000; ++i) {
            const uint32_t first = (rng() % (INT32_MAX / 4 - kLocalQuadCount)) * 6;
            const uint32_t count = 6 * (1 + rng() % kLocalQuadCount);
            ASSERT_TRUE(CanUseLocalCpuRun(first, count));
            const uint32_t base = LocalVertexBase(first);
            for (uint32_t k : {0u, count - 1, static_cast<uint32_t>(rng() % count)}) {
                const uint32_t local = k / 6 * 4 + pattern[k % 6];
                const uint32_t global = (first + k) / 6 * 4 + pattern[(first + k) % 6];
                ASSERT_LT(local, UINT16_MAX);
                ASSERT_EQ(base + local, global);
                ASSERT_LE(base, INT32_MAX);
            }
        }
    }

    TEST(CpuTerrainIndices, GatherLimits) {
        constexpr IndexRun runs[] = {{2, 60, 12}, {2, 6, 6}, {2, 48, 12}, {3, 0, 6}};
        const std::span<const IndexRun> ranges(runs);
        const auto batch = GatherableRuns(ranges, 72, 30);
        EXPECT_EQ(batch.runs, 3);
        EXPECT_EQ(batch.indices, 30);
        EXPECT_EQ(GatherableRuns(ranges, 72, 29).runs, 2);
        EXPECT_EQ(GatherableRuns(ranges, 71, 30).runs, 0);
        EXPECT_EQ(GatherableRuns(ranges, 72, 36).runs, 3);
        for (const IndexRun bad : {IndexRun{0, 1, 6}, IndexRun{0, 0, 5}, IndexRun{0, 0, 0},
                                   IndexRun{0, 0, 774}, IndexRun{0, UINT32_MAX - 3, 6}})
            EXPECT_EQ(GatherableRuns(std::span(&bad, 1), UINT32_MAX, 32768).runs, 0);
        std::array<uint32_t, 30> gathered{};
        GatherQuadIndices(reinterpret_cast<uint8_t*>(gathered.data()), ranges.first(batch.runs));
        size_t position = 0;
        for (const IndexRun& run : ranges.first(batch.runs))
            for (uint32_t k = run.first; k < run.first + run.count; ++k)
                EXPECT_EQ(gathered[position++], k / 6 * 4 + pattern[k % 6]);
    }

    TEST(CpuTerrainIndices, GatheredRunsMatchTheSharedPattern) {
        std::mt19937 rng(74);
        // Compare disjoint, overlapping and repeated ranges against the real shared pattern.
        constexpr uint32_t sharedQuads = 1024;
        constexpr uint32_t maxQuadsPerRun = 128;
        std::array<uint32_t, sharedQuads * 6> shared{};
        perlin::WriteQuadIndices(shared.data(), 0, sharedQuads);
        std::array<IndexRun, 16> randomRuns{};
        std::array<uint32_t, 16 * maxQuadsPerRun * 6> output{};
        for (unsigned sample = 0; sample < 10000; ++sample) {
            for (auto& run : randomRuns) {
                const uint32_t quads = 1 + rng() % maxQuadsPerRun;
                run = {0, static_cast<uint32_t>(rng() % (sharedQuads + 1 - quads)) * 6, quads * 6};
            }
            const std::span<const IndexRun> input(randomRuns);
            const auto all = GatherableRuns(input, shared.size(), output.size());
            ASSERT_EQ(all.runs, input.size());
            GatherQuadIndices(reinterpret_cast<uint8_t*>(output.data()), input);
            size_t offset = 0;
            for (const IndexRun& run : input) {
                ASSERT_EQ(std::memcmp(output.data() + offset, shared.data() + run.first,
                                      run.count * sizeof(uint32_t)),
                          0);
                offset += run.count;
            }
            EXPECT_EQ(offset, all.indices);
        }
    }
}
