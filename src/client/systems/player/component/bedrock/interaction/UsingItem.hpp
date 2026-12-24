#pragma once
#include "client/systems/player/component/bedrock/interaction/HeldItem.hpp"

#include <algorithm>
#include <cstdint>
#include <glm/glm.hpp>
#include <limits>
#include <optional>

namespace perlin::interaction {
    inline constexpr int kUseUntilReleased = -1;

    struct UsingItem {
        HeldItem item;
        uint64_t startTick = 0;
        int duration = kUseUntilReleased;
        bool oncePerPress = false;
        std::optional<glm::ivec3> brushedBlock;

        int ticks(uint64_t now) const {
            const uint64_t elapsed = now - std::min(now, startTick);
            return static_cast<int>(std::min(elapsed, uint64_t{std::numeric_limits<int>::max()}));
        }
        bool complete(uint64_t now) const {
            return duration >= 0 && ticks(now) >= duration;
        }
    };
}
