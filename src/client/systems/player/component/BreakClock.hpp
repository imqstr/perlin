#pragma once

namespace perlin::interaction {
    struct BreakClock {
        static constexpr double kTick = 0.05;

        double elapsed = 0.0;
    };
}
