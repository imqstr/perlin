#pragma once
#include "util/Ecs.hpp"

#include <span>

namespace perlin::movement {
    struct MovementSystems {
        std::span<const ecs::System> permission = {};
        // Reads the blocks around the player.
        std::span<const ecs::System> sense = {};
        // Decides what the player does.
        std::span<const ecs::System> tick = {};
        // Turns the decision into the input of the physics.
        std::span<const ecs::System> prepare = {};
        // Moves the player.
        std::span<const ecs::System> travel = {};
        // Runs once the server knows where the player went.
        std::span<const ecs::System> afterMove = {};
    };

    extern const MovementSystems bedrockMovement;
}
