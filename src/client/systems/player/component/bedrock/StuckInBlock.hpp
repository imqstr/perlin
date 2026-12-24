#pragma once
#include "world/movement/PhysicsNumerics.hpp"

namespace perlin::movement {
    // The web, bush or powder snow around the actor slows its next move.
    struct StuckInBlock {
        physics::bds::Float3 multiplier{};
    };
}
