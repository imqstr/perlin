#pragma once
#include "util/Ecs.hpp"
#include "world/movement/PlayerPhysics.hpp"
#include "world/movement/ShulkerLid.hpp"

#include <array>
#include <optional>
#include <span>

namespace perlin::movement {
    struct MovementSystems {
        std::span<const ecs::System> permission = {};
        // Feels the water at the head. Runs again for every tick that a correction replays.
        std::span<const ecs::System> immerse = {};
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
        // How far the lid of a shulker box pushes a body. Only the server of a Bedrock world pushes.
        std::optional<std::array<double, 3>> (*lidPush)(const physics::ShulkerLid& lid,
                                                        const physics::Box& body) = nullptr;
        // Carries the player as far as something else pushes.
        std::span<const ecs::System> carry = {};
    };
}
