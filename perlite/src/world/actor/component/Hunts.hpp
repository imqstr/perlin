#pragma once

namespace perlin::server::actor {
    struct Hunts {
        double range = 0;
        int forgetTicks = 0;
        bool mustSee = true;
    };
}
