#pragma once
#include "client/systems/player/component/HeldItem.hpp"

namespace perlin::interaction {
    // The use is over but the button is still down, so the same item starts again.
    struct UseFinished {
        HeldItem item;
    };
}
