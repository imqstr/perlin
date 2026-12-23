#pragma once

namespace perlin::movement {
    // The direction to move in, relative to the body.
    struct TravelIntent {
        float forward = 0, strafe = 0;
    };
}
