#pragma once
#include "world/movement/MovementEffects.hpp"

#include <vector>

namespace perlin::movement {
    // The movement effects that start this tick, such as the boost of a rocket.
    struct StartingEffects {
        std::vector<physics::bds::MovementEffect> effects;
    };
}
