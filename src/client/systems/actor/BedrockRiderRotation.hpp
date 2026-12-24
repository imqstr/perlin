#pragma once

#include "client/systems/actor/BodyYaw.hpp"

#include <algorithm>
#include <optional>

namespace perlin::entity {
    struct BedrockRiderRotation {
        std::optional<bool> locked;
        std::optional<float> maxAngle, seatYawOffset;

        void Merge(const BedrockRiderRotation& update) {
            if (update.locked)
                locked = update.locked;
            if (update.maxAngle)
                maxAngle = update.maxAngle;
            if (update.seatYawOffset)
                seatYawOffset = update.seatYawOffset;
        }

        float BodyYaw(float mountYaw, float headYaw, bool mob = false) const {
            if (locked.value_or(false))
                return math::WrapDegrees(mountYaw + seatYawOffset.value_or(0));
            return mob ? BodyWithinReach(mountYaw, headYaw, 85.0f) : headYaw;
        }

        float ViewYaw(float mountYaw, float viewYaw, float mountTurn) const {
            if (!locked.value_or(false))
                return viewYaw;
            const float center = BodyYaw(mountYaw, viewYaw);
            const float limit = std::clamp(maxAngle.value_or(0), 0.0f, 180.0f);
            const float turn = math::WrapDegrees(viewYaw - center) + mountTurn;
            return math::WrapDegrees(center + std::clamp(turn, -limit, limit));
        }
    };
}
