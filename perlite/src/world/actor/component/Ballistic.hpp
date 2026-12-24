#pragma once

namespace perlin::server::actor {
    // Clients work out the flight from the motion, so the position is only corrected now and then.
    struct Ballistic {
        bool resting = false;
    };
}
