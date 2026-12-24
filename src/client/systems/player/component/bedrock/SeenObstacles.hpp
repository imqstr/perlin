#pragma once
#include "world/movement/PlayerCollision.hpp"

namespace perlin::movement {
    // What the last move could run into.
    struct SeenObstacles {
        physics::bds::Float3 from{};
        physics::collision::Obstacles obstacles;
    };

    // A replayed tick keeps the blocks of its first run.
    struct RememberedObstacles {
        SeenObstacles seen;
    };
}
