#include "client/systems/renderer/gpu/terrain/TerrainIndexPattern.hpp"

#include <array>
#include <cstddef>
#include <cstdint>
#include <cstdio>
#include <cstring>
#include <random>
#include <span>

using namespace perlin::gpu;

namespace {
    constexpr std::array<uint32_t, 6> pattern{0, 1, 2, 0, 2, 3};
    struct Run {
        uint32_t page, first, count;
    };

    constexpr uint32_t es32 = (3u << 22) | (2u << 12);
    static_assert(LocalGlesTerrainRun(es32, 1, 600000, kLocalIndexCount));
    static_assert(!LocalGlesTerrainRun(0, 1, 0, 6));
    static_assert(!LocalGlesTerrainRun(es32 - 1, 1, 0, 6));
    static_assert(!LocalGlesTerrainRun(es32, 2, 0, 6));
    static_assert(!LocalGlesTerrainRun(es32, 1, 0, kLocalIndexCount + 6));
    static_assert(!LocalGlesTerrainRun(es32, 1, 1, 6));

    int CheckLocalRuns(std::mt19937& rng) {
        if (CanUseLocalCpuRun(1, 6) || CanUseLocalCpuRun(0, 0) || CanUseLocalCpuRun(0, 7) ||
            CanUseLocalCpuRun(0, kLocalIndexCount + 6) || CanUseLocalCpuRun(UINT32_MAX - 3, 12))
            return 1;
        if (!CanUseLocalCpuRun(0, kLocalIndexCount) || !BatchCpuTerrainRuns(4, true, true, 4) ||
            BatchCpuTerrainRuns(3, true, true, 4) || BatchCpuTerrainRuns(4, true, true, 3) ||
            BatchCpuTerrainRuns(5, false, false, 10) || !BatchCpuTerrainRuns(2, true, false, 2))
            return 2;
        for (unsigned i = 0; i < 100000; ++i) {
            const uint32_t first = (rng() % (INT32_MAX / 4 - kLocalQuadCount)) * 6;
            const uint32_t count = 6 * (1 + rng() % kLocalQuadCount);
            if (!CanUseLocalCpuRun(first, count))
                return 3;
            const uint32_t base = LocalVertexBase(first);
            for (uint32_t k : {0u, count - 1, static_cast<uint32_t>(rng() % count)}) {
                const uint32_t local = k / 6 * 4 + pattern[k % 6];
                const uint32_t global = (first + k) / 6 * 4 + pattern[(first + k) % 6];
                if (local >= UINT16_MAX || base + local != global || base > INT32_MAX)
                    return 4;
            }
        }
        return 0;
    }

    int CheckGatherLimits() {
        constexpr Run runs[] = {{2, 60, 12}, {2, 6, 6}, {2, 48, 12}, {3, 0, 6}};
        const std::span<const Run> ranges(runs);
        const auto batch = GatherableRuns(ranges, 72, 30);
        if (batch.runs != 3 || batch.indices != 30 || GatherableRuns(ranges, 72, 29).runs != 2 ||
            GatherableRuns(ranges, 71, 30).runs || GatherableRuns(ranges, 72, 36).runs != 3)
            return 5;
        for (const Run bad :
             {Run{0, 1, 6}, Run{0, 0, 5}, Run{0, 0, 0}, Run{0, 0, 774}, Run{0, UINT32_MAX - 3, 6}})
            if (GatherableRuns(std::span(&bad, 1), UINT32_MAX, 32768).runs)
                return 6;
        std::array<uint32_t, 30> gathered{};
        GatherQuadIndices(reinterpret_cast<uint8_t*>(gathered.data()), ranges.first(batch.runs));
        size_t position = 0;
        for (const Run& run : ranges.first(batch.runs))
            for (uint32_t k = run.first; k < run.first + run.count; ++k)
                if (gathered[position++] != k / 6 * 4 + pattern[k % 6])
                    return 7;
        return 0;
    }

    int CheckGatheredIndices(std::mt19937& rng) {
        // Compare disjoint, overlapping and repeated ranges against the real shared pattern.
        constexpr uint32_t sharedQuads = 1024;
        constexpr uint32_t maxQuadsPerRun = 128;
        std::array<uint32_t, sharedQuads * 6> shared{};
        perlin::WriteQuadIndices(shared.data(), 0, sharedQuads);
        std::array<Run, 16> randomRuns{};
        std::array<uint32_t, 16 * maxQuadsPerRun * 6> output{};
        for (unsigned sample = 0; sample < 10000; ++sample) {
            for (auto& run : randomRuns) {
                const uint32_t quads = 1 + rng() % maxQuadsPerRun;
                run = {0, static_cast<uint32_t>(rng() % (sharedQuads + 1 - quads)) * 6, quads * 6};
            }
            const std::span<const Run> input(randomRuns);
            const auto all = GatherableRuns(input, shared.size(), output.size());
            if (all.runs != input.size())
                return 8;
            GatherQuadIndices(reinterpret_cast<uint8_t*>(output.data()), input);
            size_t offset = 0;
            for (const Run& run : input) {
                if (std::memcmp(output.data() + offset, shared.data() + run.first,
                                run.count * sizeof(uint32_t)))
                    return 9;
                offset += run.count;
            }
            if (offset != all.indices)
                return 10;
        }
        return 0;
    }
}

int main() {
    std::mt19937 rng(74);
    if (const int failure = CheckLocalRuns(rng))
        return failure;
    if (const int failure = CheckGatherLimits())
        return failure;
    if (const int failure = CheckGatheredIndices(rng))
        return failure;
    std::puts("100000 local ranges and 10000 gathered terrain batches preserve the original indices");
}
