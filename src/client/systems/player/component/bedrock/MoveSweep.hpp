#pragma once
#include "world/movement/PlayerCollision.hpp"

namespace perlin::movement {
    // A move of the body through the blocks around it.
    struct MoveSweep {
        physics::bds::CollisionBox start{};
        physics::collision::Obstacles obstacles;
        physics::bds::CollisionVector requested{};
        physics::bds::CollisionVector recoveryLimits{};
        physics::bds::CollisionMove resolved;
    };
}
