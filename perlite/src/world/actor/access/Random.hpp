#pragma once
#include <cstdint>
#include <random>

namespace perlin::server::actor {
    // The one random sequence of a dimension's actors.
    struct Random {
        std::mt19937 engine{0xC0FFEE};

        int below(int limit) {
            return static_cast<int>(engine() % static_cast<unsigned>(limit));
        }
        bool oneIn(int chances) {
            return below(chances) == 0;
        }
        int pick(int lowest, int highest) {
            return std::uniform_int_distribution<int>(lowest, highest)(engine);
        }
        double between(double lowest, double highest) {
            return std::uniform_real_distribution<double>(lowest, highest)(engine);
        }
    };
}
