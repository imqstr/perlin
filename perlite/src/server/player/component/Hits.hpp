#pragma once
#include "server/player/DamageCause.hpp"

#include <vector>

namespace perlin::server::player {
    struct Hit {
        float amount;
        DamageCause cause;
    };

    // The damage of the world around the player that has not been dealt yet.
    struct Hits {
        std::vector<Hit> waiting;

        void Add(float amount, DamageCause cause) {
            waiting.push_back({amount, cause});
        }
    };
}
