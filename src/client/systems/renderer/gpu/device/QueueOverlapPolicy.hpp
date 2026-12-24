#pragma once
#include <cstddef>
#include <cstdint>

namespace perlin::gpu {
    inline bool OverlapGraphicsPrefix(bool asyncCull, bool shadowNeedsCull, bool packRunning,
                                      std::size_t shadowDraws, uint64_t skinVertices, bool skinEligible) {
        return asyncCull && !shadowNeedsCull && !packRunning &&
               (shadowDraws >= 64 || (skinEligible && skinVertices >= 8192));
    }
}
