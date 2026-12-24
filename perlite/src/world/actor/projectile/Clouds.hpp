#pragma once
#include <cstdint>
#include <optional>
#include <unordered_map>
#include <vector>

namespace perlin::server::actor {
    // A cloud on the ground that touches who stands in it: a lingering potion, or the dragon's breath.
    struct Cloud {
        double x = 0, y = 0, z = 0;
        float radius = 3, growth = 0;
        int ticks = 0, duration = 600;
        uint64_t owner = 0;
        std::optional<int> potion;
        std::unordered_map<uint64_t, int> nextTouch;
    };

    struct Clouds {
        std::vector<Cloud> clouds;
    };
}
