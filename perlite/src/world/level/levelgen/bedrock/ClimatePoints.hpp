#pragma once
#include <cstdint>

namespace perlin::server::bedrock {
    // Temperature, humidity, continentalness, erosion, depth and weirdness times 10000, as pairs of
    // inclusive bounds, and the biome placed inside them (an index into kBiomeTable).
    struct ClimateBox {
        int16_t bounds[12];
        uint8_t biome;
    };
    extern const ClimateBox kClimateBoxes[];
    extern const int kClimateBoxCount;
}
