#pragma once
#include "world/level/chunk/Chunk.hpp"

#include <cstdint>
#include <array>
#include <span>
#include <memory>
#include <vector>
#include "world/level/levelgen/bedrock/Random.hpp"

namespace perlin::server::bedrock {
    class SurfaceSimplex;
}

namespace perlin::server::vanilla {
    // Shared legacy Perlin octave used by the dimension density grids.
    struct LegacyDimensionOctave {
        std::array<float, 3> origin{};
        std::array<int, 512> perm{};
        explicit LegacyDimensionOctave(bedrock::MersenneTwister& random, bool reverseOrigin = false);
        float Sample(float x, float y, float z) const;
        void Add(std::span<float> out, int width, int height, int cx, int cz, float horizontal,
                 float vertical, float frequency) const;
    };
    // Bedrock's legacy Nether density grid. One MT stream initializes both 16-octave
    // limit stacks and the 8-octave blend stack. Coordinates are sampled on 4x8x4 cells.
    // This replaces the Java legacy LCG density approximation, not the biome or feature pass.
    class LegacyNetherDensity {
    public:
        explicit LegacyNetherDensity(int64_t seed);
        void Fill(int chunkX, int chunkZ, std::span<float> out) const;
        float At(int x, int y, int z) const;

    private:
        static constexpr int kGridWidth = 5, kGridHeight = 17;
        using Grid = std::array<float, kGridWidth * kGridWidth * kGridHeight>;
        Grid Corners(int chunkX, int chunkZ) const;
        int64_t seed;
        std::vector<LegacyDimensionOctave> minimum, maximum, blend;
    };

    // MT-based End terrain density. Uses an independent seed-derived
    // simplex island field after the limit/blend noise stacks, and the old
    // vertical island slides. No reference-world or chunk lookup is involved.
    class LegacyEndDensity {
    public:
        explicit LegacyEndDensity(int64_t seed);
        void Fill(int chunkX, int chunkZ, std::span<float> out) const;
        float At(int x, int y, int z) const;
        // Raw island field at 8-block terrain cell coordinates, [-100, 80].
        float IslandHeight(int cellX, int cellZ) const;

    private:
        static constexpr int kGridWidth = 3, kGridHeight = 33;
        using Grid = std::array<float, kGridWidth * kGridWidth * kGridHeight>;
        Grid Corners(int chunkX, int chunkZ) const;
        int64_t seed;
        std::vector<LegacyDimensionOctave> minimum, maximum, blend;
        std::shared_ptr<const bedrock::SurfaceSimplex> islands;
    };

    // Two seed-derived, altitude-independent climate fields. The MT normal
    // noise parameters are a measured approximation of the BDS biome field.
    class LegacyNetherClimate {
    public:
        explicit LegacyNetherClimate(int64_t seed);
        std::array<float, 2> At(int x, int z) const;

    private:
        std::array<std::vector<LegacyDimensionOctave>, 2> fields;
    };

    struct NetherBedrockLayers {
        std::array<uint8_t, 256> floor{}, roof{}; // x-major, z-minor
    };
    bedrock::MersenneTwister NetherChunkRandom(int chunkX, int chunkZ);
    NetherBedrockLayers NetherBedrock(int chunkX, int chunkZ);

    // Forest material pass runs against the unmodified density column. Bedrock
    // is stamped separately; roofThickness identifies the first cell below it.
    void ApplyNetherForestSurface(std::span<const uint16_t, 128> substrate, std::span<uint16_t, 128> out,
                                  uint16_t foundation, uint16_t lava, uint16_t top, uint8_t roofThickness);
    // Capped biomes select floor and ceiling materials independently and
    // apply variable-depth caps against the unmodified density column.
    void ApplyNetherCappedSurface(std::span<const uint16_t, 128> substrate, std::span<uint16_t, 128> out,
                                  uint16_t foundation, uint16_t floor, uint16_t ceiling, int floorDepth,
                                  int ceilingDepth, bool beach, uint16_t gravel, int seaLevel);

    // Built-in legacy features share a chunk-seeded MT stream. The visitor
    // must consume shape draws even when its output lies outside the target.
    enum class NetherLegacyFeature {
        OpenSpring,
        Fire,
        Glowstone,
        BrownMushroom,
        RedMushroom,
        Gold,
        Quartz,
        ClosedSpring,
        Magma,
        Gravel,
        Blackstone
    };
    template <class Visitor> void NetherLegacyFeatureSchedule(int64_t seed, int cx, int cz, Visitor&& visit) {
        const auto level = static_cast<uint32_t>(bedrock::LevelSeed32(seed));
        bedrock::MersenneTwister r(
            bedrock::DecorationSeed(level, bedrock::LargeFeatureMultipliers(level), cx, cz));
        using F = NetherLegacyFeature;
        auto scatter = [&](F kind, int count, int offset, int bottom, int range, int size = 0) {
            for (int i = 0; i < count; ++i) {
                const int x = cx * 16 + offset + r.NextInt(16);
                const int y = bottom + r.NextInt(range);
                const int z = cz * 16 + offset + r.NextInt(16);
                visit(kind, x, y, z, size, r);
            }
        };
        scatter(F::OpenSpring, 8, 8, 4, 120);
        const int fire = r.NextInt(r.NextInt(10) + 1) + 1;
        scatter(F::Fire, fire, 8, 4, 120);
        const int glow = r.NextInt(r.NextInt(10) + 1);
        scatter(F::Glowstone, glow, 8, 4, 120);
        scatter(F::Glowstone, 10, 8, 0, 128);
        if (r.NextInt(1) == 0)
            scatter(F::BrownMushroom, 1, 8, 0, 128);
        if (r.NextInt(1) == 0)
            scatter(F::RedMushroom, 1, 8, 0, 128);
        scatter(F::Gold, 10, 0, 10, 108, 10);
        scatter(F::Quartz, 16, 0, 10, 108, 14);
        scatter(F::ClosedSpring, 16, 0, 10, 108);
        scatter(F::Magma, 9, 0, 23, 14, 28);
        scatter(F::Gravel, 2, 0, 5, 32, 33);
        scatter(F::Blackstone, 2, 0, 5, 32, 33);
    }

    // Ancient debris is scattered after a fresh decoration seed and the
    // biome's legacy decoration calls. The sparse-ore feature attempts up to
    // three candidates via independent, increasingly long cardinal walks.
    struct NetherDebrisCluster {
        std::array<int, 3> origin{};
        std::array<std::array<int, 3>, 3> candidates{};
        int count = 0;
    };
    template <class Visitor>
    void NetherDebrisSchedule(int64_t seed, int cx, int cz, int biomeDraws, Visitor&& visit) {
        const auto level = static_cast<uint32_t>(bedrock::LevelSeed32(seed));
        bedrock::MersenneTwister r(
            bedrock::DecorationSeed(level, bedrock::LargeFeatureMultipliers(level), cx, cz));
        r.Skip(biomeDraws);
        constexpr std::array<std::array<int, 3>, 6> directions{
            {{0, -1, 0}, {0, 1, 0}, {0, 0, -1}, {0, 0, 1}, {-1, 0, 0}, {1, 0, 0}}};
        for (int i = 0; i < 5; ++i) {
            NetherDebrisCluster c;
            c.origin = {cx * 16 + r.NextInt(16), 8 + r.NextInt(i < 2 ? 16 : 112), cz * 16 + r.NextInt(16)};
            c.count = r.NextInt(i < 2 ? 4 : 3);
            for (int j = 0; j < c.count; ++j) {
                auto pos = c.origin;
                for (int step = 0; step < 2 * j; ++step) {
                    const auto& d = directions[r.NextInt(6)];
                    for (int axis = 0; axis < 3; ++axis)
                        pos[axis] += d[axis];
                }
                c.candidates[j] = pos;
            }
            visit(c);
        }
    }

    // The nether's features in one chunk: fire, glowstone, the ores (quartz, gold, magma, ancient
    // debris, gravel, blackstone, soul sand), lava springs, mushrooms, the fungus forests with their
    // roots and vines, and basalt. `region` holds the undecorated chunks around (see Generator.hpp).
    void DecorateNether(int64_t seed, int chunkX, int chunkZ, const ChunkColumn* const region[],
                        ChunkColumn& out);
}
