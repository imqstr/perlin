#pragma once

#include <chrono>
#include <iterator>

namespace perlin::replay {
    constexpr double kSpeedSteps[] = {0.1, 0.25, 0.5, 1.0, 2.0, 4.0, 8.0, 16.0};
    constexpr int kSpeedStepCount = static_cast<int>(std::size(kSpeedSteps));

    constexpr int kNormalSpeedIndex = 3;
    static_assert(kSpeedSteps[kNormalSpeedIndex] == 1.0);

    // Scrubbing requires both a replay-time displacement and a wall-clock interval.
    constexpr double kSeekDragMinMs = 40.0;
    constexpr auto kSeekDragMinInterval = std::chrono::milliseconds(70);
    constexpr auto kClickGrace = std::chrono::milliseconds(150);
    constexpr double kJumpMs = 5000.0, kFineJumpMs = 1000.0;
    constexpr double kRemoveKeyToleranceMs = 400.0;
}
