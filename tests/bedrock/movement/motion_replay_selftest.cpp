#include "client/systems/player/MotionReplay.hpp"
#include <array>
#include <cstdio>

int main() {
    using perlin::player_movement::MotionReplayIndex;
    struct Record {
        uint64_t tick;
    };
    std::array<Record, 200> history{};
    for (size_t i = 0; i < history.size(); ++i)
        history[i].tick = 1000 + i;
    const auto check = [&](int window, uint64_t stamp, size_t expected) {
        const size_t result = MotionReplayIndex(history, window, stamp);
        if (result != expected)
            std::fprintf(stderr, "window=%d stamp=%llu expected=%zu got=%zu\n", window,
                         static_cast<unsigned long long>(stamp), expected, result);
        return result == expected;
    };
    if (!check(40, 1000, 161) || !check(40, 1160, 161) || !check(40, 1197, 198) || !check(40, 1199, 200) ||
        !check(40, 1200, 200) || !check(0, 1197, 200) || !check(-1, 1197, 200) || !check(1, 1197, 200) ||
        !check(500, 989, 1) || !check(40, 0, 200))
        return 1;
    history.back().tick = 1200;
    // Even if the first pair exists, replaying over a subsequent gap would lose a tick of travel.
    if (!check(40, 1197, 200) || !check(40, 1198, 200) || !check(40, 1199, 200))
        return 1;
    history.back().tick = 1199;
    history[196].tick = 1195;
    // A duplicate or missing tick before the impulse does not invalidate newer, continuous inputs.
    if (!check(40, 1194, 200) || !check(40, 1197, 198))
        return 1;
    return MotionReplayIndex(std::array<Record, 0>{}, 40, 5) == 0 ? 0 : 1;
}
