#pragma once
#include "world/level/levelgen/bedrock/Random.hpp"

#include <array>
#include <cstdint>
#include <string_view>
#include <vector>

namespace perlin::server::nether {
    // The seed that named noises and block positions draw their randoms from.
    class PositionalSeed {
    public:
        explicit PositionalSeed(bedrock::LegacyRandom& parent) : seed(parent.NextLong()) {}
        bedrock::LegacyRandom Named(std::string_view name) const;
        bedrock::LegacyRandom At(int x, int y, int z) const {
            return bedrock::LegacyRandom(bedrock::BlockSeed(x, y, z) ^ seed);
        }

    private:
        int64_t seed;
    };

    // Two detuned stacks of double precision noise, sampled on the ground plane.
    class WastesNoise {
    public:
        WastesNoise(bedrock::LegacyRandom random, int firstOctave, double baseAmplitude,
                    const std::vector<double>& octaves);
        float At(int x, int z) const;

    private:
        struct Layer {
            Layer(bedrock::LegacyRandom random, double frequency, float amplitude);
            float Sample(double x, double z) const;
            double frequency;
            float amplitude;
            std::array<double, 3> origin{};
            std::array<uint8_t, 256> perm{};
        };
        std::vector<Layer> layers;
    };
}
