#pragma once
#include "world/movement/Landing.hpp"

#include <vector>

namespace perlin::movement {
    // The blocks inside the body that act on it.
    struct InsideBlocks {
        struct Bubble {
            bool down, surface;
        };
        std::vector<Bubble> bubbles;
        std::vector<physics::bds::BlockPosition> honey;
        bool web = false, powderSnow = false, berryBush = false;

        bool empty() const {
            return bubbles.empty() && honey.empty() && !web && !powderSnow && !berryBush;
        }
    };
}
