#pragma once

namespace perlin::movement {
    // A web, a bush or powder snow that slows the next move.
    struct StuckInBlock {
        float horizontal = 0, vertical = 0;
    };
}
