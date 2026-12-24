#pragma once
#include "client/systems/player/component/bedrock/PredictedTick.hpp"

#include <cstddef>
#include <entt/entity/registry.hpp>
#include <optional>

namespace perlin::movement {
    void applyTeleport(entt::registry& actors, entt::entity actor,
                       const std::optional<session::ServerMotion>& teleport);
    // The obstacles of the last move, if the actor moved through blocks.
    std::optional<SeenObstacles> takeObstacles(entt::registry& actors, entt::entity actor);
    void applyMotion(physics::State& state, const std::optional<std::array<double, 3>>& motion);

    // Simulates the ticks from the first one on again and returns where the player ends up.
    Body replay(PredictedTicks& history, size_t first, Body start, const physics::World& world);
}
