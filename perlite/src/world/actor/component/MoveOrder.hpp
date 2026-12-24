#pragma once

namespace perlin::server::actor {
    struct MoveOrder {
        double x = 0, y = 0, z = 0;
        float speed = 1;
        int ticks = 0;
    };
}
