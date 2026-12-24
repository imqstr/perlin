#include "world/level/levelgen/OreVein.hpp"
#include "world/level/levelgen/nether/NetherFeatures.hpp"
#include "world/level/levelgen/nether/NetherView.hpp"

#include <utility>

namespace perlin::server::nether {
    namespace {
        // A lava source in rock with one open side, or with none when closed.
        void PlaceSpring(SourceView& v, int x, int y, int z, bool closed) {
            const uint16_t rock = v.blocks.netherrack;
            if (v.Get(x, y + 1, z) != rock || (v.Get(x, y, z) != rock && !v.Air(x, y, z))) {
                return;
            }
            int solid = 0, open = 0;
            static constexpr int sides[5][3] = {{1, 0, 0}, {-1, 0, 0}, {0, 0, 1}, {0, 0, -1}, {0, -1, 0}};
            for (const auto& d : sides) {
                const uint16_t n = v.Get(x + d[0], y + d[1], z + d[2]);
                solid += n == rock;
                open += n == BlockRegistry::kAir;
            }
            if (closed ? solid == 5 : solid == 4 && open == 1) {
                v.Set(x, y, z, v.blocks.lava);
            }
        }

        // The first draw minus the second.
        int Difference(bedrock::MersenneTwister& r, int bound) {
            const int first = r.NextInt(bound);
            return first - r.NextInt(bound);
        }

        void GrowGlowstone(SourceView& v, bedrock::MersenneTwister& r, int x, int y, int z) {
            const auto& id = v.blocks;
            const uint16_t above = v.Get(x, y + 1, z);
            if (!v.Air(x, y, z) || (above != id.netherrack && above != id.basalt && above != id.blackstone)) {
                return;
            }
            v.Set(x, y, z, id.glowstone);
            static constexpr int neighbours[6][3] = {{1, 0, 0},  {-1, 0, 0}, {0, 1, 0},
                                                     {0, -1, 0}, {0, 0, 1},  {0, 0, -1}};
            for (int i = 0; i < 1500; ++i) {
                const int pz = z + Difference(r, 8), py = y - r.NextInt(12), px = x + Difference(r, 8);
                if (!v.Air(px, py, pz)) {
                    continue;
                }
                int touching = 0;
                for (const auto& d : neighbours) {
                    touching += v.Get(px + d[0], py + d[1], pz + d[2]) == id.glowstone;
                }
                if (touching == 1) {
                    v.Set(px, py, pz, id.glowstone);
                }
            }
        }

        void PlacePatch(SourceView& v, bedrock::MersenneTwister& r, ScatterKind kind, int x, int y, int z) {
            const auto& id = v.blocks;
            for (int i = 0; i < 64; ++i) {
                const int pz = z + Difference(r, 8), py = y + Difference(r, 4), px = x + Difference(r, 8);
                if (!v.Air(px, py, pz)) {
                    continue;
                }
                const uint16_t below = v.Get(px, py - 1, pz);
                if (kind == ScatterKind::Fire) {
                    if (below == id.netherrack) {
                        v.Set(px, py, pz, id.fire);
                    } else if (below == id.soulSoil || below == id.soulSand) {
                        v.Set(px, py, pz, id.soulFire);
                    }
                } else if (below == id.netherrack || below == id.crimsonNylium || below == id.warpedNylium ||
                           below == id.soulSoil) {
                    v.Set(px, py, pz, kind == ScatterKind::BrownMushroom ? id.brownMushroom : id.redMushroom);
                }
            }
        }

        uint16_t OreOf(ScatterKind kind, const FeatureBlocks& id) {
            switch (kind) {
            case ScatterKind::Gold:
                return id.gold;
            case ScatterKind::Quartz:
                return id.quartz;
            case ScatterKind::Magma:
                return id.magma;
            case ScatterKind::Gravel:
                return id.gravel;
            default:
                return id.blackstone;
            }
        }
    }

    namespace {
        SourceBlocks ScatteredBlocks(const View& view, int64_t seed, int cx, int cz) {
            SourceView v(view, cx, cz);
            ScatterSchedule(
                seed, cx, cz,
                [&](ScatterKind kind, int x, int y, int z, int size, bedrock::MersenneTwister& random) {
                    switch (kind) {
                    case ScatterKind::OpenSpring:
                    case ScatterKind::ClosedSpring:
                        PlaceSpring(v, x, y, z, kind == ScatterKind::ClosedSpring);
                        break;
                    case ScatterKind::Glowstone:
                        GrowGlowstone(v, random, x, y, z);
                        break;
                    case ScatterKind::Fire:
                    case ScatterKind::BrownMushroom:
                    case ScatterKind::RedMushroom:
                        PlacePatch(v, random, kind, x, y, z);
                        break;
                    default: {
                        const uint16_t ore = OreOf(kind, v.blocks);
                        OreVein(random, x, y, z, size).ForEach([&](int bx, int by, int bz) {
                            if (v.Get(bx, by, bz) == v.blocks.netherrack) {
                                v.Set(bx, by, bz, ore);
                            }
                        });
                    }
                    }
                });
            for (auto& chunk : v.written.chunks) {
                chunk.shrink_to_fit();
            }
            return std::move(v.written);
        }
    }

    void PlaceScattered(View& view, int64_t seed, ChunkCache<SourceBlocks>& sources) {
        // Every shape stays within its source chunk and that chunk's east and south neighbours.
        for (int oz = -1; oz <= 0; ++oz) {
            for (int ox = -1; ox <= 0; ++ox) {
                const int cx = view.chunkX + ox, cz = view.chunkZ + oz;
                const auto placed = sources.Get(cx, cz, [&] {
                    return ScatteredBlocks(view, seed, cx, cz);
                });
                view.Place(*placed, cx, cz);
            }
        }
    }

    void PlaceAncientDebris(View& view, int64_t seed) {
        static constexpr int sides[6][3] = {{0, -1, 0}, {0, 1, 0},  {0, 0, -1},
                                            {0, 0, 1},  {-1, 0, 0}, {1, 0, 0}};
        const auto& id = view.blocks;
        for (int oz = -1; oz <= 1; ++oz) {
            for (int ox = -1; ox <= 1; ++ox) {
                const int cx = view.chunkX + ox, cz = view.chunkZ + oz;
                SourceView v(view, cx, cz);
                const int draws = view.BiomeAt(cx * 16 + 8, cz * 16 + 8) == kSoulSandValleyId ? 2 : 1;
                DebrisSchedule(seed, cx, cz, draws, [&](const DebrisCluster& cluster) {
                    for (int i = 0; i < cluster.count; ++i) {
                        const auto [x, y, z] = cluster.candidates[i];
                        const uint16_t old = v.Get(x, y, z);
                        if (old != id.netherrack && old != id.basalt && old != id.blackstone) {
                            continue;
                        }
                        bool exposed = false;
                        for (const auto& d : sides) {
                            exposed |= v.Air(x + d[0], y + d[1], z + d[2]);
                        }
                        if (!exposed) {
                            v.Set(x, y, z, id.debris);
                        }
                    }
                });
                view.Place(v.written, cx, cz);
            }
        }
    }

    void PlaceSoulSand(View& view, int64_t seed) {
        constexpr int count = 12, size = 12;
        const uint32_t level = static_cast<uint32_t>(bedrock::LevelSeed32(seed));
        const auto multipliers = bedrock::LargeFeatureMultipliers(level);
        const uint32_t rule =
            bedrock::FeatureRuleHash("minecraft:nether_soul_sand_underground_feature_rules");
        const auto& id = view.blocks;
        for (int oz = -2; oz <= 1; ++oz) {
            for (int ox = -2; ox <= 1; ++ox) {
                const int cx = view.chunkX + ox, cz = view.chunkZ + oz;
                if (!view.HasBiome(cx, cz, kSoulSandValleyId)) {
                    continue;
                }
                const uint32_t ruleSeed =
                    bedrock::FeatureRuleSeed(bedrock::DecorationSeed(level, multipliers, cx, cz), rule);
                bedrock::MersenneTwister scatter(ruleSeed), shape(ruleSeed);
                for (int n = 0; n < count; ++n) {
                    const int z = cz * 16 + scatter.NextInt(16);
                    const int y = scatter.NextInt(32);
                    const int x = cx * 16 + scatter.NextInt(16);
                    if (view.BiomeAt(x, z) != kSoulSandValleyId) {
                        continue;
                    }
                    OreVein(shape, x, y, z, size).ForEach([&](int bx, int by, int bz) {
                        if ((bx >> 4) == view.chunkX && (bz >> 4) == view.chunkZ &&
                            view.Get(bx, by, bz) == id.netherrack) {
                            view.Set(bx, by, bz, id.soulSand);
                        }
                    });
                }
            }
        }
    }
}
