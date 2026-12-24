#pragma once
#include <cstdint>
#include <random>
#include <utility>
#include <vector>
namespace perlin::server {
    // Shared item applicability, level ranges and incompatibility groups from
    // the existing enchanting registry. RNG and selection are not BDS-exact.
    std::vector<std::pair<int16_t, int16_t>> RandomLootEnchants(int16_t item, int levels, bool treasure,
                                                                bool single, std::mt19937& rng);
}
