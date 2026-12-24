#pragma once
#include <array>

namespace perlin::server {
    // A small step for everything that touches a box in the world.
    struct Push {
        int dimension = 0;
        std::array<double, 3> low{}, high{}, by{};

        // The place is the middle of the entity's feet.
        bool Touches(double x, double y, double z, double width, double height) const {
            return x + width / 2 > low[0] && x - width / 2 < high[0] && y + height > low[1] && y < high[1] &&
                   z + width / 2 > low[2] && z - width / 2 < high[2];
        }
    };
}
