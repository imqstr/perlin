#pragma once

#include <cstdint>

namespace perlin::physics {
    struct Box;
}

namespace perlin {
    // Returns a state-specific visual override, never a collision or picking shape.
    const physics::Box* BlockOutlineShape(uint16_t id);
}
