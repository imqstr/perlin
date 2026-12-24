#pragma once
#include "util/Ecs.hpp"

#include <span>

namespace perlin::interaction {
    // The session reports the requests of one list before the next list runs.
    struct ItemUseSystems {
        std::span<const ecs::System> beforeMovement;
        std::span<const ecs::System> afterAim;
        std::span<const ecs::System> click;
        std::span<const ecs::System> release;
    };

    extern const ItemUseSystems bedrockItemUse;
    extern const std::span<const ecs::System> settleUse;
    extern const std::span<const ecs::System> startUse;
    extern const std::span<const ecs::System> endUse;
}
