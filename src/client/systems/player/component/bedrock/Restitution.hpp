#pragma once
#include "world/movement/PhysicsNumerics.hpp"

namespace perlin::movement {
    // The velocity that a bouncy block gives back.
    struct Restitution {
        physics::bds::Float3 velocity{};
    };
}
