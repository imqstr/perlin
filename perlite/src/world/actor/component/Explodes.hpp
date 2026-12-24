#pragma once

namespace perlin::server::actor {
    struct Explodes {
        float power = 3;
        float swellStart = 0, swellStop = 0;
        int fuseTicks = 0;
    };
}
