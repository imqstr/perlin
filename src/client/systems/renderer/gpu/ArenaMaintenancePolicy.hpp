#pragma once
#include <algorithm>
#include <cstdint>
#include <cstddef>

namespace perlin::gpu {
    // Limit individual committed allocations on shared-memory D3D12 adapters.
    constexpr uint64_t SharedTerrainPageBytes(uint64_t requested) {
        return std::min<uint64_t>(requested, 32ull << 20);
    }

    constexpr uint64_t PatternCapacity(uint64_t want, uint64_t reserved, bool pressure, bool sharedD3D) {
        // Reserve space for a typical shared page once. Only stage the occupied prefix.
        constexpr uint64_t eightMiB = (8ull << 20) / (6 * sizeof(uint32_t));
        const uint64_t spare = pressure ? 0 : std::min<uint64_t>(want, 344064);
        const uint64_t normal = std::min(reserved, want + spare);
        return sharedD3D && !pressure ? std::max(normal, std::min(reserved, eightMiB)) : normal;
    }

    inline bool TerrainMemoryPressure(bool previous, bool valid, uint64_t budget, uint64_t usage) {
        if (!valid || !budget)
            return false;
        // Enter at 90%, leave at 80%. No overflowing multiplication.
        return previous ? usage >= budget - budget / 5 : usage >= budget - budget / 10;
    }
    // Keep one warm page in normal play; memory pressure and explicit trim
    // may release it too. Occupied pages can never be reclaimed by this path.
    inline bool TerrainPageReclaimable(bool unused, std::size_t liveCount, bool trim, bool pressure,
                                       bool retiring) {
        return unused && (liveCount > 1 || trim || pressure || retiring);
    }
    inline unsigned TerrainIdleFrames(bool trim, bool pressure, unsigned inFlight) {
        return trim || pressure ? std::max(8u, inFlight + 2u) : 600u;
    }
}
