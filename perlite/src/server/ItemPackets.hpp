#pragma once
#include <cstdint>
#include <vector>

namespace perlin::server {
    // The item packets, the same for every player: encoded once, when all items are known.
    struct ItemPackets {
        std::vector<uint8_t> registry, creative;

        static ItemPackets Build();
    };
}
