#pragma once
// The surface pass: bedrock floor, then each column's top, filler and sea-floor materials from its biome's
// surface builder (overworld, swamp, frozen ocean, badlands), with icebergs and terracotta bands.

#include "world/level/levelgen/bedrock/BiomeVolume.hpp"
#include "world/level/levelgen/bedrock/Fill.hpp"

#include <algorithm>
#include <array>
#include <memory>
#include <vector>

namespace perlin::server::bedrock {

    // 2D/3D simplex noise as the surface code samples it, and its octave stack.
    class SurfaceSimplex {
    public:
        template <class R> SurfaceSimplex(R& random, bool newOrder);
        float Corners2d(float x, float y) const;
        float Sample2d(float x, float y) const {
            return Corners2d(x, y) * 70.0f;
        }
        float Sample3d(float x, float y, float z) const;
        void AddRegion(std::array<float, 256>& buffer, float originX, float originZ, float step,
                       float amplitude) const;

    private:
        int P(int i) const {
            return perm[static_cast<size_t>(i)];
        }
        std::array<float, 3> origin;
        std::array<uint8_t, 512> perm;
    };

    class PerlinSimplex {
    public:
        template <class R> PerlinSimplex(R& random, int levels, bool newOrder) {
            for (int i = 0; i < levels; i++)
                this->levels.emplace_back(random, newOrder);
        }
        float Sum2d(float x, float z) const;
        float Sum3d(float x, float y, float z) const;
        std::array<float, 256> Region(int chunkX, int chunkZ) const;
        std::array<float, 256> Region(int chunkX, int chunkZ, float scale) const;

    private:
        std::vector<SurfaceSimplex> levels;
    };

    struct SurfacePalette {
        uint16_t air = 0, bedrock, stone, water, lava, sand, redSand, suspiciousSand, sandstone, redSandstone,
                 gravel, ice, packedIce, blueIce, snowBlock, coarseDirt, grassBlock, hardenedClay;
        std::array<uint16_t, 16> terracotta;
        std::array<uint16_t, 7> foundation;
        SurfacePalette();
        bool IsFoundation(uint16_t b) const {
            return std::find(foundation.begin(), foundation.end(), b) != foundation.end();
        }
        bool IsLiquid(uint16_t b) const {
            return b == water || b == lava;
        }
        bool IsSand(uint16_t b) const {
            return b == sand || b == redSand || b == suspiciousSand;
        }
    };

    struct Materials {
        uint16_t top, mid, seaFloor, foundation;
    };

    struct BiomeSurface {
        enum class Builder : uint8_t { None, Overworld, Swamp, FrozenOcean, Badlands };
        Builder builder = Builder::None;
        float temperature = 0;
        bool partiallyFrozen = false, pillars = false, hasForest = false;
        Materials materials{};
    };

    class SurfacePass {
    public:
        SurfacePass(int64_t seed, const PositionalFactory& factory);
        void Build(const BedrockTerrain& terrain, ProtoChunk& chunk, const BiomeVolume& biomes,
                   const SurfaceWindow& preliminary) const;

    private:
        // A column of the chunk with what its biome puts on it.
        struct Site;
        bool BuildIceberg(Site& site) const;
        void BuildBadlands(Site& site, MersenneTwister& random) const;
        float TemperatureAt(const BiomeSurface& surface, int x, int z) const;

        SurfacePalette palette;
        std::array<BiomeSurface, 256> biomes; // by network id
        PerlinSimplex depth, swamp, frozenMajor, frozenMinor;
        NormalNoise icebergSurface, icebergPillar, icebergRoof;
        PositionalFactory icebergFactory;
        NormalNoise clayBandsOffset, badlandsSurface, badlandsPillar, badlandsRoof;
        std::array<uint8_t, 192> bands;
    };
}
