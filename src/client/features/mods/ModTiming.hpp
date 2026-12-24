#pragma once

#include <algorithm>
#include <chrono>
#include <cstdint>

namespace perlin::mods {
    // The host interprets API ticks as elapsed time, even while simulation is paused.
    inline constexpr std::chrono::milliseconds kHostTick{50};
    inline constexpr int32_t kMaxOverrideTicks = 200;
    inline constexpr int32_t kMaxOverlayTicks = 72000;
    inline constexpr int32_t kMaxPostEffectTicks = 72000;

    // Callers handle disabled and indefinite overrides before scheduling a temporary one.
    constexpr std::chrono::steady_clock::time_point OverrideExpiry(std::chrono::steady_clock::time_point now,
                                                                   int32_t ticks) {
        return now + kHostTick * std::clamp(ticks, 1, kMaxOverrideTicks);
    }

    inline std::chrono::steady_clock::time_point OverrideExpiry(int32_t ticks) {
        return OverrideExpiry(std::chrono::steady_clock::now(), ticks);
    }
}
