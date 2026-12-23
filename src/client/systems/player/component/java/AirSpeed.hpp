#pragma once

namespace perlin::movement {
    // How fast a player in the air gathers speed. A sprint counts from the tick after it started.
    struct AirSpeed {
        float value = 0.02f;
    };
}
