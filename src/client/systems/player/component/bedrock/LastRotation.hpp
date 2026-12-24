#pragma once
#include "world/movement/Rotation.hpp"

namespace perlin::movement {
    // Where the player looked in the last tick.
    struct LastRotation {
        physics::bds::Rotation rotation;
    };
}
