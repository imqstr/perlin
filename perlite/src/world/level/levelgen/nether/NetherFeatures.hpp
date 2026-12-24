#pragma once
#include "world/level/chunk/Chunk.hpp"
#include "world/level/levelgen/ChunkCache.hpp"
#include "world/level/levelgen/bedrock/Random.hpp"

#include <array>
#include <cstdint>

namespace perlin::server::nether {
    struct SourceBlocks;
    enum class ScatterKind {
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

    inline bedrock::MersenneTwister DecorationRandom(int64_t seed, int cx, int cz) {
        const auto level = static_cast<uint32_t>(bedrock::LevelSeed32(seed));
        return bedrock::MersenneTwister(
            bedrock::DecorationSeed(level, bedrock::LargeFeatureMultipliers(level), cx, cz));
    }

    // Origins of the features that share a source chunk's stream. The visitor draws the shape of each from
    // `random`, wherever its blocks land.
    template <class Visitor> void ScatterSchedule(int64_t seed, int cx, int cz, Visitor&& visit) {
        auto r = DecorationRandom(seed, cx, cz);
        using K = ScatterKind;
        auto scatter = [&](K kind, int count, int offset, int bottom, int range, int size = 0) {
            for (int i = 0; i < count; ++i) {
                const int x = cx * 16 + offset + r.NextInt(16);
                const int y = bottom + r.NextInt(range);
                const int z = cz * 16 + offset + r.NextInt(16);
                visit(kind, x, y, z, size, r);
            }
        };
        scatter(K::OpenSpring, 8, 8, 4, 120);
        const int fire = r.NextInt(r.NextInt(10) + 1) + 1;
        scatter(K::Fire, fire, 8, 4, 120);
        const int glow = r.NextInt(r.NextInt(10) + 1);
        scatter(K::Glowstone, glow, 8, 4, 120);
        scatter(K::Glowstone, 10, 8, 0, 128);
        r.Skip(1);
        scatter(K::BrownMushroom, 1, 8, 0, 128);
        r.Skip(1);
        scatter(K::RedMushroom, 1, 8, 0, 128);
        scatter(K::Gold, 10, 0, 10, 108, 10);
        scatter(K::Quartz, 16, 0, 10, 108, 14);
        scatter(K::ClosedSpring, 16, 0, 10, 108);
        scatter(K::Magma, 9, 0, 23, 14, 28);
        scatter(K::Gravel, 2, 0, 5, 32, 33);
        scatter(K::Blackstone, 2, 0, 5, 32, 33);
    }

    struct DebrisCluster {
        std::array<int, 3> origin{};
        std::array<std::array<int, 3>, 3> candidates{};
        int count = 0;
    };
    // Ancient debris: up to three candidates by origin, each found by a longer random walk. The biome's own
    // decoration uses the first `biomeDraws` words of the stream.
    template <class Visitor>
    void DebrisSchedule(int64_t seed, int cx, int cz, int biomeDraws, Visitor&& visit) {
        auto r = DecorationRandom(seed, cx, cz);
        r.Skip(biomeDraws);
        constexpr std::array<std::array<int, 3>, 6> directions{
            {{0, -1, 0}, {0, 1, 0}, {0, 0, -1}, {0, 0, 1}, {-1, 0, 0}, {1, 0, 0}}};
        for (int i = 0; i < 5; ++i) {
            DebrisCluster c;
            c.origin = {cx * 16 + r.NextInt(16), 8 + r.NextInt(i < 2 ? 16 : 112), cz * 16 + r.NextInt(16)};
            c.count = r.NextInt(i < 2 ? 4 : 3);
            for (int j = 0; j < c.count; ++j) {
                auto pos = c.origin;
                for (int step = 0; step < 2 * j; ++step) {
                    const auto& d = directions[r.NextInt(6)];
                    for (int axis = 0; axis < 3; ++axis) {
                        pos[axis] += d[axis];
                    }
                }
                c.candidates[j] = pos;
            }
            visit(c);
        }
    }

    // `region` holds the undecorated chunks around (see Generator.hpp), `sources` what the chunks nearby scatter.
    void DecorateNether(int64_t seed, int chunkX, int chunkZ, const ChunkColumn* const region[],
                        ChunkCache<SourceBlocks>& sources, ChunkColumn& out);
}
