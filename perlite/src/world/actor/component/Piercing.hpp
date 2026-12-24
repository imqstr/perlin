#pragma once
#include <cstdint>
#include <vector>

namespace perlin::server::actor {
    struct Piercing {
        int remaining = 0;
        std::vector<uint64_t> hit;
    };
}
