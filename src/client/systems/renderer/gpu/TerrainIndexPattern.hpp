#pragma once
#include "client/systems/gfx/QuadIndices.hpp"
#include <algorithm>
#include <span>
#include <cstdint>
#include <cstddef>

namespace perlin::gpu {
    // Leave 0xffff unused (also safe for backends with strip-cut state).
    inline constexpr uint32_t kLocalQuadCount = 16383;
    inline constexpr uint32_t kLocalIndexCount = kLocalQuadCount * 6;
    inline constexpr uint32_t kOptLocalIndices = 8u;
    constexpr uint32_t LocalRunCount(uint32_t count) noexcept {
        return count / kLocalIndexCount + (count % kLocalIndexCount != 0);
    }
    constexpr uint32_t LocalVertexBase(uint32_t first) noexcept {
        return first / 6 * 4;
    }
    constexpr uint32_t LocalRunLength(uint32_t count) noexcept {
        return std::min(count, kLocalIndexCount);
    }
    constexpr bool CanUseLocalCpuRun(uint32_t first, uint32_t count) noexcept {
        return first % 6 == 0 && count != 0 && count % 6 == 0 && count <= kLocalIndexCount &&
               uint64_t{first} + count <= uint64_t{UINT32_MAX} + 1 && LocalVertexBase(first) <= INT32_MAX;
    }
    // CPU-written arguments for a handful of draws cost more work than native direct calls on DX12.
    constexpr bool BatchCpuTerrainRuns(size_t count, bool multi, bool dx12, uint32_t limit) noexcept {
        return multi && count >= (dx12 ? 4u : 2u) && count <= limit;
    }
    // Metal has no multi-draw on this path. Gather only small runs in submission
    // order, with a bounded upload. Never include the gaps between visible runs.
    struct QuadBatch {
        size_t runs = 0;
        uint32_t indices = 0;
    };
    template <class Run>
    constexpr QuadBatch GatherableRuns(std::span<const Run> runs, uint32_t patternSize, uint32_t budget) {
        QuadBatch batch;
        for (const auto& r : runs) {
            if (r.page != runs.front().page || !r.count || r.count > 768 || r.count % 6 || r.first % 6 ||
                uint64_t{r.first} + r.count > patternSize || r.count > budget - batch.indices)
                break;
            batch.indices += r.count;
            ++batch.runs;
        }
        return batch;
    }

    template <class Run> void GatherQuadIndices(uint8_t* dst, std::span<const Run> runs) {
        for (const auto& r : runs) {
            WriteQuadSuffix(dst, r.first / 6, (r.first + r.count) / 6);
            dst += r.count * sizeof(uint32_t);
        }
    }

    // Upper bound for any partition of total indices into at most runs nonempty ranges.
    constexpr uint32_t LocalRunBound(uint32_t total, uint32_t runs) noexcept {
        return total && runs ? runs + (total - 1) / kLocalIndexCount : 0;
    }
}
