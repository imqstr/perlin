#pragma once
#include "world/level/levelgen/bedrock/Surface.hpp"
#include "world/level/levelgen/nether/NetherNoise.hpp"
#include "world/level/levelgen/nether/WastesNoise.hpp"

#include <array>
#include <cstdint>
#include <span>
#include <vector>

namespace perlin::server::nether {
    struct BedrockLayers {
        std::array<uint8_t, 256> floor{}, roof{}; // x-major, z-minor
    };
    bedrock::MersenneTwister ChunkRandom(int chunkX, int chunkZ);
    // The first draws of the chunk's random.
    BedrockLayers DrawBedrock(bedrock::MersenneTwister& random);

    // Both read the density column `substrate` and write the finished column.
    void ApplyForestSurface(std::span<const uint16_t, 128> substrate, std::span<uint16_t, 128> out,
                            uint16_t foundation, uint16_t lava, uint16_t top, uint8_t roofThickness);
    void ApplyCappedSurface(std::span<const uint16_t, 128> substrate, std::span<uint16_t, 128> out,
                            uint16_t foundation, uint16_t floor, uint16_t ceiling, int floorDepth,
                            int ceilingDepth, bool beach, uint16_t gravel, int seaLevel);

    // Replaces bare netherrack with the materials of each column's biome, then stamps the bedrock.
    class Surface {
    public:
        explicit Surface(int64_t seed);
        void Build(int chunkX, int chunkZ, const BiomeGrid& biomes, std::span<uint16_t> blocks) const;

    private:
        struct Palette {
            uint16_t netherrack, lava, bedrock, gravel, soulSand, soulSoil, basalt, blackstone, crimsonNylium,
                warpedNylium, wartBlock;
            Palette();
        };
        void BuildWastes(int x, int z, std::span<uint16_t, 128> column) const;
        uint16_t ForestTop(int x, int z, bool crimson) const;
        Palette palette;
        PositionalSeed positional;
        WastesNoise wastesDepth, soulSandLayer, gravelLayer;
        std::vector<LegacyOctave> materials;
        bedrock::PerlinSimplex depth, adjustment;
    };
}
