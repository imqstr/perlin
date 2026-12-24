#pragma once

namespace perlin::movement {
    // The horizontal move that the player last tried, and from where.
    struct MoveAttempt {
        float x = 0, z = 0, fromX = 0, fromZ = 0;
    };
}
