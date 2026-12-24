#pragma once

namespace perlin::movement {
    // The surface at the start of the tick. The friction is 1 in the air.
    struct Footing {
        float friction = 1.0f;
        bool soulSand = false;
    };
}
