#pragma once

namespace perlin::movement {
    struct WalkDistance {
        float total = 0, previous = 0;

        float lastTick() const {
            return total - previous;
        }
    };
}
