#pragma once

namespace perlin::movement {
    // A web, a bush or powder snow that slows the next move.
    struct JavaStuckInBlock {
        float horizontal = 0, vertical = 0;
    };
}
