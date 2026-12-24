#pragma once
#include "util/Ecs.hpp"

#include <span>

namespace perlin::interaction {
    // The session reports the requests of one list before the next list runs.
    struct BlockBreakSystems {
        std::span<const ecs::System> stop;
        std::span<const ecs::System> start;
        std::span<const ecs::System> mine;
    };

    extern const BlockBreakSystems bedrockBlockBreaking;
    extern const std::span<const ecs::System> startBreak;
    extern const std::span<const ecs::System> stopBreak;
}
