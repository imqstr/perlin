#pragma once
#include "util/Angles.hpp"

#include <algorithm>
#include <cmath>

namespace perlin::entity {
    // The body stays within reach of the head and gives way early once the head is turned far.
    inline float BodyWithinReach(float body, float headYaw, float reach) {
        const float gap = std::clamp(math::WrapDegrees(headYaw - body), -reach, reach);
        const float excess = std::max(std::abs(gap) - 50.0f, 0.0f);
        return math::WrapDegrees(headYaw - gap + std::copysign(excess * 0.75f, gap));
    }
}
