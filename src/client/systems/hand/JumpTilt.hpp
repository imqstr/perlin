#pragma once

#include <algorithm>
#include <cmath>

namespace perlin::jump_tilt {
    inline float Tick(float current, bool onGround, double movedY) {
        constexpr double maxVerticalStep = 3.92;
        constexpr float verticalScale = 0.2f;
        constexpr float pitchGain = 15.0f;
        constexpr float responsePerTick = 0.8f;

        float target = 0.0f;
        if (!onGround && std::isfinite(movedY)) {
            const float step = static_cast<float>(-std::clamp(movedY, -maxVerticalStep, maxVerticalStep));
            target = std::atan(step * verticalScale) * pitchGain;
        }
        return current + (target - current) * responsePerTick;
    }

    constexpr float Angle(bool enabled, float previous, float current, float partial) {
        return enabled ? previous + (current - previous) * std::clamp(partial, 0.0f, 1.0f) : 0.0f;
    }
}
