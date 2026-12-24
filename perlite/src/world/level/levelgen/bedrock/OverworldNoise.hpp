#pragma once
// The single-precision noises of the Bedrock overworld router: improved Perlin noise, its octave sums,
// the paired "normal" noise, and the blended limit/main noise that shapes the terrain grid.

#include "world/level/levelgen/bedrock/Random.hpp"

#include <array>
#include <cmath>
#include <span>
#include <vector>

namespace perlin::server::bedrock {

    inline float Lerp(float alpha, float p0, float p1) {
        return p0 + alpha * (p1 - p0);
    }
    inline float Fade(float t) {
        return t * t * t * (t * (t * 6.0f - 15.0f) + 10.0f);
    }
    float Gradient(int hash, float x, float y, float z);
    // Xoroshiro's top 53 bits as a double, at the overworld router's exact unit.
    inline double RouterDouble(Xoroshiro& random) {
        return static_cast<double>(static_cast<uint64_t>(random.NextLong()) >> 11) * 1.1102230246251565e-16;
    }

    class ImprovedNoise {
    public:
        // The corners of one cell for all heights in it, on its west and its east side: north and south at the
        // bottom, then at the top. One adds up to along + slope * y + across.
        struct Cell {
            struct Side {
                float along[4], slope[4], across[4];
            };
            Side west, east;
        };
        explicit ImprovedNoise(Xoroshiro& random);
        float SampleCell(float x, float y, float z, int cellX, int cellY, int cellZ) const;
        Cell CellAt(float x, float z, int cellX, int cellY, int cellZ) const;
        std::array<float, 3> origin;

    private:
        int P(int index) const {
            return perm[static_cast<size_t>(index & 255)];
        }
        std::array<uint8_t, 256> perm;
    };

    class MultiOctaveNoise {
    public:
        MultiOctaveNoise(Xoroshiro& random, int firstOctave, std::span<const double> amplitudes);
        float Sample(float x, float y, float z) const;

    private:
        friend class NoiseColumn;
        struct Octave {
            ImprovedNoise noise;
            float inputFactor;
            float valueFactor;
        };
        std::vector<Octave> octaves;
    };

    class NormalNoise {
    public:
        NormalNoise(Xoroshiro& random, int firstOctave, std::span<const double> amplitudes);
        NormalNoise(Xoroshiro&& random, int firstOctave, std::span<const double> amplitudes)
            : NormalNoise(random, firstOctave, amplitudes) {}
        float Value(float x, float y, float z) const;

    private:
        friend class NoiseColumn;
        static constexpr float kSecondScale = 1.0181268f;
        MultiOctaveNoise first, second;
        float valueFactor;
    };

    // A normal noise at one x and z after the other. Heights that share a noise cell share its corners.
    class NoiseColumn {
    public:
        explicit NoiseColumn(const NormalNoise& noise);
        void MoveTo(float x, float z);
        float Value(float y);

    private:
        struct Octave {
            const MultiOctaveNoise::Octave* source;
            float x, z, fadeX, fadeZ;
            int cellX, cellZ;
            float floorY; // of the corners, NaN when there are none yet
            ImprovedNoise::Cell cell;
        };
        static void Move(std::span<Octave> octaves, float x, float z);
        static float Sum(std::span<Octave> octaves, float y);
        std::vector<Octave> octaves;
        size_t firstCount;
        float valueFactor;
    };

    inline constexpr int kGridColumns = 4;

    struct TerrainBuffers {
        std::vector<float> minLimit, maxLimit, main;
    };

    class LegacyBlendedNoise {
    public:
        explicit LegacyBlendedNoise(const PositionalFactory& factory);
        void Fill(TerrainBuffers& buffers, std::array<float, 3> position, int gridLevels) const;

    private:
        struct Level {
            std::array<float, 3> origin;
            std::array<int32_t, 512> perm;
            explicit Level(Xoroshiro& random);
            void ReadArea(float power, float* out, std::array<float, 3> position, std::array<float, 3> scale,
                          int gridLevels) const;
        };
        static void Accumulate(const std::vector<Level>& levels, std::vector<float>& out,
                               std::array<float, 3> position, std::array<float, 3> scale, int gridLevels);
        std::vector<Level> minLimit, maxLimit, main;
    };
}
