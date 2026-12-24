#pragma once
#include "world/level/levelgen/bedrock/Random.hpp"

#include <array>
#include <span>

namespace perlin::server {
    // One octave of the old improved noise that the Nether and End density grids use.
    class LegacyOctave {
    public:
        explicit LegacyOctave(bedrock::MersenneTwister& random);
        float Sample(float x, float y, float z) const;
        void Add(std::span<float> out, int width, int height, int cx, int cz, float horizontal,
                 float vertical, float frequency) const;

    private:
        std::array<float, 3> origin{};
        std::array<int, 512> perm{};
    };
}
