#pragma once

#include <algorithm>
#include <cstddef>
#include <cstdint>

namespace perlin::player_movement {
    // The local history also serves attribute and position corrections. Only the server's
    // retained window is available for rewinding a velocity change.
    template <class History>
    size_t MotionReplayIndex(const History& history, int32_t window, uint64_t stamp) {
        const size_t end = history.size();
        if (window <= 1 || end < 2 || !stamp || stamp >= history.back().tick)
            return end;
        const size_t start = end - std::min(end, static_cast<size_t>(window));
        const uint64_t boundary = std::max(stamp, history[start].tick);
        for (size_t i = start + 1; i < end; ++i) {
            if (history[i].tick <= boundary)
                continue;
            // Do not insert a velocity across missing input frames.
            if (history[i - 1].tick == boundary && history[i].tick == boundary + 1)
                return i;
            break;
        }
        return end;
    }
}
