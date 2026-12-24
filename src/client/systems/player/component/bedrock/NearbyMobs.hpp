#pragma once
#include "world/movement/PlayerPhysics.hpp"

#include <vector>

namespace perlin::movement {
    struct NearbyMobs {
        std::vector<physics::Box> boxes;
    };
}
