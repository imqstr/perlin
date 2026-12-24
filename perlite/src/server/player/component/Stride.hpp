#pragma once

namespace perlin::server::player {
    // The last movement: where it ended, and how far it went over the ground.
    struct Stride {
        double x = 0.0, z = 0.0;
        double length = 0.0;
        double drop = 0.0; // how far down
    };
}
