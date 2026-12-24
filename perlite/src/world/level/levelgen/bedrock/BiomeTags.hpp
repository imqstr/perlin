#pragma once
#include "world/level/levelgen/bedrock/Biomes.hpp"

#include <bitset>
#include <string_view>

namespace perlin::server::bedrock {
    // What a biome's name says about it.
    struct BiomeTraits {
        explicit BiomeTraits(const BiomeInfo& biome);
        std::string_view name;
        bool generated, ocean, river, swamp, badlands, snow, sand, cave, stone, forest;
    };

    // The network ids of the biomes with a tag, or of the one biome with that name.
    std::bitset<256> BiomesTagged(std::string_view tag);
}
