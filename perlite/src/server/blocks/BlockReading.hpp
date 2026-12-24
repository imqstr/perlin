#pragma once
#include <cstdint>
#include <optional>

namespace perlin::server {
    // What a comparator reads from a block that is not a container: a bulb, composter, cake or
    // cauldron. Nothing for other blocks.
    std::optional<int> BlockReading(uint16_t block);
}
