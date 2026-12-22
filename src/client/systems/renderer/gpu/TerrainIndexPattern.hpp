#pragma once
#include "client/systems/gfx/QuadIndices.hpp"
#include <algorithm>
#include <span>
#include <cstdint>
#include <cstddef>

namespace perlin::gpu {
    // Leave 0xffff unused (also safe for backends with strip-cut state).
    inline constexpr uint32_t kLocalQuadCount = 16383;
    inline constexpr uint32_t kLocalIndexCount = kLocalQuadCount * kIndicesPerQuad;
    inline constexpr uint32_t kOptLocalIndices = 8u;
    constexpr uint32_t LocalRunCount(uint32_t count) noexcept {
        return count / kLocalIndexCount + (count % kLocalIndexCount != 0);
    }
    constexpr uint32_t LocalVertexBase(uint32_t first) noexcept {
        return first / kIndicesPerQuad * kVerticesPerQuad;
    }
    constexpr uint32_t LocalRunLength(uint32_t count) noexcept {
        return std::min(count, kLocalIndexCount);
    }
    constexpr bool CanUseLocalCpuRun(uint32_t first, uint32_t count) noexcept {
        return first % kIndicesPerQuad == 0 && count != 0 && count % kIndicesPerQuad == 0 &&
               count <= kLocalIndexCount && uint64_t{first} + count <= uint64_t{UINT32_MAX} + 1 &&
               LocalVertexBase(first) <= INT32_MAX;
    }
    // CPU-written arguments for a handful of draws cost more work than native direct calls on DX12.
    constexpr bool BatchCpuTerrainRuns(size_t count, bool multi, bool dx12, uint32_t limit) noexcept {
        const size_t minimumBatchSize = dx12 ? 4u : 2u;
        return multi && count >= minimumBatchSize && count <= limit;
    }
    // ES 3.2 guarantees base-vertex drawing. Keep indirect commands unchanged
    // because some ES multi-draw extensions reserve the base-vertex field.
    constexpr bool LocalGlesTerrainRun(uint32_t version, size_t runs, uint32_t first, uint32_t count) {
        const auto major = (version >> 22) & 127u;
        const auto minor = (version >> 12) & 1023u;
        return runs == 1 && (major > 3 || (major == 3 && minor >= 2)) && CanUseLocalCpuRun(first, count);
    }
    // Without native multi-draw, gather only small runs in submission
    // order, with a bounded upload. Never include the gaps between visible runs.
    struct QuadBatch {
        size_t runs = 0;
        uint32_t indices = 0;
    };
    template <class Run>
    constexpr QuadBatch GatherableRuns(std::span<const Run> runs, uint32_t patternSize, uint32_t budget) {
        constexpr uint32_t maxRunIndices = 128 * kIndicesPerQuad;
        QuadBatch batch;
        for (const auto& run : runs) {
            if (run.page != runs.front().page || !run.count || run.count > maxRunIndices ||
                run.count % kIndicesPerQuad || run.first % kIndicesPerQuad ||
                uint64_t{run.first} + run.count > patternSize || run.count > budget - batch.indices)
                break;
            batch.indices += run.count;
            ++batch.runs;
        }
        return batch;
    }

    template <class Run> void GatherQuadIndices(uint8_t* dst, std::span<const Run> runs) {
        for (const auto& run : runs) {
            WriteQuadSuffix(dst, run.first / kIndicesPerQuad, (run.first + run.count) / kIndicesPerQuad);
            dst += run.count * sizeof(uint32_t);
        }
    }

    // Upper bound for any partition of total indices into at most runs nonempty ranges.
    constexpr uint32_t LocalRunBound(uint32_t total, uint32_t runs) noexcept {
        return total && runs ? runs + (total - 1) / kLocalIndexCount : 0;
    }
}
