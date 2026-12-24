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
        // Replay consumes every frame from the impulse to the present. A gap or duplicate
        // anywhere in that suffix makes the simulated displacement unreliable.
        for (size_t i = end - 1; i > start; --i) {
            if (history[i].tick <= history[i - 1].tick || history[i].tick - history[i - 1].tick != 1)
                return end;
            if (history[i - 1].tick == boundary)
                return i;
        }
        return end;
    }
}
