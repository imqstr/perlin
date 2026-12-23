#pragma once
#include "util/Ecs.hpp"

#include <span>

namespace perlin::movement {
    struct MovementSystems {
        std::span<const ecs::System> permission;
        std::span<const ecs::System> tick;
    };

    extern const MovementSystems bedrockMovement;
    extern const MovementSystems javaMovement;
}
