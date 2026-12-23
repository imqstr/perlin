#pragma once

namespace perlin::movement {
    struct SwimInput {
        bool headInWater = false, touchesWater = false;
        bool canDive = false;
        bool sprints = false;
        bool hungry = false;
        // The stick itself, and what sneaking and item use leave of it.
        bool pushes = false, moves = false;
    };
}
