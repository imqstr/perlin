#pragma once
#include "world/movement/PlayerPhysics.hpp"

#include <vector>

namespace perlin::movement {
    struct SpinAttack {
        int ticks = 0;
    };

    struct SpinStarted {};
    struct SpinEnded {};

    // The mobs that a spin may hit.
    struct SpinTargets {
        std::vector<physics::Box> boxes;
    };
}
