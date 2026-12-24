#pragma once
#include "client/systems/gfx/QuadIndices.hpp"
#include <cstddef>
#include <cstdint>
#include <span>
#include <vector>

namespace perlin::gpu {
    struct ArenaAllocation {
        uint32_t offset, count;
    };
    struct ArenaMove {
        size_t page;
        uint32_t from, to, count;
    };

    // Reserve every destination before recording any GPU copy. A failed fit
    // restores all free ranges, leaving the original live page untouched.
    // Candidates must exclude the source, empty pages and incompatible layouts.
    template <class Fit, class Reserve, class Release>
    bool PlanArenaEvacuation(std::span<const ArenaAllocation> allocations, std::span<const size_t> candidates,
                             uint32_t vertexLimit, std::vector<ArenaMove>& moves, Fit fit, Reserve reserve,
                             Release release) {
        moves.clear();
        const auto rollback = [&] {
            for (const auto& move : moves)
                release(move.page, move.to, move.count);
            moves.clear();
            return false;
        };

        constexpr size_t noPage = static_cast<size_t>(-1);
        constexpr uint32_t alignmentMask = kVerticesPerQuad - 1;
        for (const auto& allocation : allocations) {
            if (!allocation.count || ((allocation.count | allocation.offset) & alignmentMask))
                return rollback();
            size_t bestPage = noPage;
            uint32_t bestSize = UINT32_MAX;
            for (size_t page : candidates) {
                const uint32_t size = fit(page, allocation.count);
                if (size >= allocation.count && (bestPage == noPage || size < bestSize)) {
                    bestPage = page;
                    bestSize = size;
                }
            }
            uint32_t destination = 0;
            if (bestPage == noPage || !reserve(bestPage, allocation.count, destination))
                return rollback();
            // The reservation must participate in rollback even if its offset is unusable.
            moves.push_back({bestPage, allocation.offset, destination, allocation.count});
            if ((destination & alignmentMask) || destination > vertexLimit ||
                allocation.count > vertexLimit - destination)
                return rollback();
        }
        return true;
    }

    constexpr uint32_t RelocatedIndex(uint32_t index, uint32_t from, uint32_t to) {
        return index - from / kVerticesPerQuad * kIndicesPerQuad + to / kVerticesPerQuad * kIndicesPerQuad;
    }
}
