#pragma once
#include "world/movement/PhysicsNumerics.hpp"

namespace perlin::movement {
    struct MoveRequest {
        physics::bds::Float3 movement{};
    };
}
