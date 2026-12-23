#pragma once
#include <array>
#include <cstdint>
#include <string_view>

namespace perlin::server {
    // The biomes the generators tell apart. The End's five are one biome on the network.
    struct GeneratorBiome {
        std::string_view name, bedrockName;
        uint8_t id; // on the network
    };
    extern const std::array<GeneratorBiome, 66> kGeneratorBiomes;

    // Index of a name such as "cherry_grove", or -1.
    int GeneratorBiomeIndex(std::string_view name);
    // Index of a network id; plains when unknown.
    uint8_t GeneratorBiomeOf(uint8_t networkId);
}
