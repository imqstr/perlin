#pragma once

namespace perlin::server::actor {
    struct Goal {
        double x = 0, y = 0, z = 0;
        double nextX = 0, nextY = 0, nextZ = 0;
    };
}
