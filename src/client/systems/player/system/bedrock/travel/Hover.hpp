#pragma once
#include "world/movement/PlayerPhysics.hpp"

#include <algorithm>
#include <cmath>

namespace perlin::movement {
    // A flyer who lets go of the movement keys brakes harder.
    inline bool hovers(const physics::MoveVector& move) {
        return std::max(std::fabs(move.forward), std::fabs(move.strafe)) < 0.01f;
    }
}
