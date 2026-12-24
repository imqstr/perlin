#pragma once
#include "util/Angles.hpp"

#include <algorithm>
#include <cmath>

namespace perlin::entity {
    // The body and the legs of a mob after the last tick. The server only sends its head and its aim.
    struct MobMotion {
        float bodyYaw = 0.0f, prevBodyYaw = 0.0f;
        float walkDistance = 0.0f;
        float walkSpeed = 0.0f, prevWalkSpeed = 0.0f;

        float BodyTurn() const {
            return math::WrapDegrees(bodyYaw - prevBodyYaw);
        }
        float BodyYawAt(float partialTick) const {
            return prevBodyYaw + BodyTurn() * std::clamp(partialTick, 0.0f, 1.0f);
        }
        float WalkSpeedAt(float partialTick) const {
            return std::lerp(prevWalkSpeed, walkSpeed, std::clamp(partialTick, 0.0f, 1.0f));
        }
        float WalkDistanceAt(float partialTick) const {
            return walkDistance - walkSpeed * (1.0f - std::clamp(partialTick, 0.0f, 1.0f));
        }
    };
}
