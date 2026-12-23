#pragma once
#include "world/movement/VerticalMotion.hpp"

namespace perlin::movement {
    // Gravity acts only on the part of the tick that is left after a bounce.
    struct BounceGravity {
        physics::bds::BounceGravityCorrection correction{};
    };
}
