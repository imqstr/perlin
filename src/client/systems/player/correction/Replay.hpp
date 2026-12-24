#pragma once
#include "client/systems/player/component/bedrock/PredictedTick.hpp"

#include <cstddef>

namespace perlin::movement {
    void applyTeleport(physics::State& state, const std::optional<session::ServerMotion>& teleport);
    void applyMotion(physics::State& state, const std::optional<std::array<double, 3>>& motion);

    // Simulates the ticks from the first one on again and returns where the player ends up.
    physics::State replay(PredictedTicks& history, size_t first, physics::State state,
                          const physics::World& world);
}
