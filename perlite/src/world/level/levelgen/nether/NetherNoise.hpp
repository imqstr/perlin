#pragma once
#include "world/level/levelgen/LegacyOctave.hpp"

#include <array>
#include <cstdint>
#include <span>
#include <vector>

namespace perlin::server::nether {
    constexpr int kHeight = 128;
    constexpr int kSeaLevel = 32;

    // Terrain density of a chunk on a 4x8x4 cell grid; positive is rock.
    class Density {
    public:
        explicit Density(int64_t seed);
        // Columns x then z, each bottom up.
        void Fill(int chunkX, int chunkZ, std::span<float, 16 * 16 * kHeight> out) const;

    private:
        static constexpr int kGridWidth = 5, kGridHeight = 17;
        using Grid = std::array<float, kGridWidth * kGridWidth * kGridHeight>;
        Grid Corners(int chunkX, int chunkZ) const;
        std::vector<LegacyOctave> minimum, maximum, blend;
    };

    enum class Biome : uint8_t { Wastes, SoulSandValley, CrimsonForest, WarpedForest, BasaltDeltas };

    // The biome of each 4x4 column group of a chunk, the same at every height.
    class BiomeGrid {
    public:
        Biome At(int x, int z) const {
            return quarts[static_cast<size_t>(((x & 15) >> 2) * 4 + ((z & 15) >> 2))];
        }
        std::array<Biome, 16> quarts{};
    };

    class Climate {
    public:
        explicit Climate(int64_t seed);
        BiomeGrid Biomes(int chunkX, int chunkZ) const;

    private:
        std::array<float, 2> At(int x, int z) const;
        std::array<std::vector<LegacyOctave>, 2> fields;
    };

    // The generator's index of a Nether biome.
    int TableIndex(Biome biome);
}
