#pragma once
#include "world/level/levelgen/LegacyOctave.hpp"
#include "world/level/levelgen/bedrock/Surface.hpp"

#include <array>
#include <cstdint>
#include <optional>
#include <span>
#include <vector>

namespace perlin::server::theend {
    constexpr int kTerrainHeight = 128;

    // The island centres within reach of a square of chunks.
    class IslandField {
    public:
        IslandField(const bedrock::SurfaceSimplex& noise, int minChunkX, int minChunkZ, int maxChunkX,
                    int maxChunkZ);
        // Height field at an 8-block cell, from -100 in the void to 80.
        float Height(int cellX, int cellZ) const;

    private:
        struct Island {
            int x, z; // chunk
            float size;
        };
        std::vector<Island> islands;
    };

    // Terrain density of a chunk on an 8x4x8 cell grid; positive is end stone.
    class Density {
    public:
        explicit Density(int64_t seed);
        IslandField Islands(int minChunkX, int minChunkZ, int maxChunkX, int maxChunkZ) const {
            return IslandField(*islands, minChunkX, minChunkZ, maxChunkX, maxChunkZ);
        }
        // Columns x then z, each bottom up. `field` covers the chunk and its east and south neighbours.
        void Fill(int chunkX, int chunkZ, const IslandField& field,
                  std::span<float, 16 * 16 * kTerrainHeight> out) const;

    private:
        static constexpr int kGridWidth = 3, kGridHeight = 33;
        using Grid = std::array<float, kGridWidth * kGridWidth * kGridHeight>;
        Grid Corners(int chunkX, int chunkZ, const IslandField& field) const;
        std::vector<LegacyOctave> minimum, maximum, blend;
        std::optional<bedrock::SurfaceSimplex> islands;
    };
}
