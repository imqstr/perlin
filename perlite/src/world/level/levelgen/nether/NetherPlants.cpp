#include "world/level/levelgen/nether/NetherFeatures.hpp"
#include "world/level/levelgen/nether/NetherView.hpp"

#include <cstdlib>

namespace perlin::server::nether {
    namespace {
        using bedrock::LegacyRandom;

        // The 64-bit decoration seed of the vines and the basalt columns.
        int64_t LegacyDecorationSeed(int64_t seed, int minX, int minZ) {
            LegacyRandom r(seed);
            const int64_t a = r.NextLong() | 1, b = r.NextLong() | 1;
            return bedrock::WrapAdd(bedrock::WrapMul(minX, a), bedrock::WrapMul(minZ, b)) ^ seed;
        }

        void PlaceFungi(View& v, int64_t seed, int cx, int cz, bool warped) {
            const auto level = static_cast<uint32_t>(seed);
            const uint32_t ruleSeed = bedrock::FeatureRuleSeed(
                bedrock::DecorationSeed(level, bedrock::LargeFeatureMultipliers(level), cx, cz),
                bedrock::FeatureRuleHash(warped ? "minecraft:huge_warped_fungus_feature"
                                                : "minecraft:huge_crimson_fungus_feature"));
            bedrock::MersenneTwister scatter(ruleSeed), shape(ruleSeed);
            for (int n = 0; n < 8; ++n) {
                const int x = cx * 16 + scatter.NextInt(16), z = cz * 16 + scatter.NextInt(16),
                          y = scatter.NextInt(120);
                if (v.BiomeAt(x, z) == (warped ? kWarpedForestId : kCrimsonForestId)) {
                    GrowHugeFungus(v, shape, x, y, z, warped);
                }
            }
        }

        void PlaceVines(View& v, LegacyRandom r, int minX, int minZ, bool warped) {
            const auto& id = v.blocks;
            const uint16_t nylium = warped ? id.warpedNylium : id.crimsonNylium;
            const auto within = [&](int bound) {
                return r.NextInt(bound);
            };
            const auto difference = [&](int bound) {
                const int first = within(bound);
                return first - within(bound);
            };
            for (int n = 0; n < 16; ++n) {
                within(16);
            }
            // Vines follow the draws of the plant patches that once shared their stream.
            for (int n = 0; n < 6; ++n) {
                const int x = minX + within(16), z = minZ + within(16), y = within(128);
                for (int i = 0; i < 64; ++i) {
                    const int dx = difference(8), dy = difference(4), dz = difference(8);
                    if (v.Air(x + dx, y + dy, z + dz) && v.Get(x + dx, y + dy - 1, z + dz) == nylium) {
                        within(warped ? 3 : 4);
                    }
                }
            }
            for (int n = 0; n < 10; ++n) {
                const int x = minX + within(16), z = minZ + within(16), y = within(128);
                if (!v.Air(x, y, z) ||
                    (warped ? v.Get(x, y - 1, z) != nylium : v.Get(x, y + 1, z) != id.netherrack)) {
                    continue;
                }
                // The length is drawn again for every block.
                for (int k = 0; k < 1 + within(8) && v.Air(x, warped ? y + k : y - k, z); ++k) {
                    v.Set(x, warped ? y + k : y - k, z, warped ? id.twistingVines : id.weepingVines);
                }
            }
        }

        void PlaceBasaltColumns(View& v, LegacyRandom r, int minX, int minZ) {
            for (int n = 0; n < 4; ++n) {
                const int x = minX + r.NextInt(16), z = minZ + r.NextInt(16);
                for (int y = 32; y < 110; ++y) {
                    if (!v.Air(x, y, z) || v.Air(x, y - 1, z)) {
                        continue;
                    }
                    const int height = 1 + r.NextInt(5), reach = r.NextInt(3);
                    for (int dx = -reach; dx <= reach; ++dx) {
                        for (int dz = -reach; dz <= reach; ++dz) {
                            for (int k = 0; k < height - std::abs(dx) - std::abs(dz); ++k) {
                                if (v.Air(x + dx, y + k, z + dz)) {
                                    v.Set(x + dx, y + k, z + dz, v.blocks.basalt);
                                }
                            }
                        }
                    }
                    break;
                }
            }
        }

        struct PlantRule {
            const char* name;
            uint8_t biome;
            int count, tries, minY;
            uint16_t FeatureBlocks::* block;
        };
        constexpr PlantRule kPlantRules[] = {
            {"minecraft:crimson_feature", kCrimsonForestId, 24, 24, 33, &FeatureBlocks::crimsonFungus},
            {"minecraft:crimson_fungus_warped_feature", kWarpedForestId, 1, 24, 33,
             &FeatureBlocks::crimsonFungus},
            {"minecraft:crimson_roots_feature", kCrimsonForestId, 80, 64, 0, &FeatureBlocks::crimsonRoots},
            {"minecraft:crimson_roots_soul_sand_valley_feature", kSoulSandValleyId, 1, 64, 0,
             &FeatureBlocks::crimsonRoots},
            {"minecraft:crimson_roots_warped_feature", kWarpedForestId, 1, 64, 0,
             &FeatureBlocks::crimsonRoots},
            {"minecraft:nether_sprouts_feature_rules", kWarpedForestId, 128, 64, 0, &FeatureBlocks::sprouts},
            {"minecraft:warped_fungus_crimson_feature", kCrimsonForestId, 2, 24, 33,
             &FeatureBlocks::warpedFungus},
            {"minecraft:warped_fungus_feature", kWarpedForestId, 20, 24, 33, &FeatureBlocks::warpedFungus},
            {"minecraft:warped_roots_feature", kWarpedForestId, 32, 64, 0, &FeatureBlocks::warpedRoots}};

        void PlaceRule(View& v, const PlantRule& rule, uint32_t ruleSeed, int cx, int cz) {
            const auto& id = v.blocks;
            const uint16_t plant = id.*rule.block;
            bedrock::MersenneTwister scatter(ruleSeed), shape(ruleSeed);
            const auto triangle = [&](int radius) {
                return shape.NextInt(radius + 1) + shape.NextInt(radius + 1) - radius;
            };
            for (int n = 0; n < rule.count; ++n) {
                const int x = cx * 16 + scatter.NextInt(16), z = cz * 16 + scatter.NextInt(16),
                          y = rule.minY + scatter.NextInt(120 - rule.minY);
                if (v.BiomeAt(x, z) != rule.biome) {
                    continue;
                }
                if (!v.Near(x, z, 8)) {
                    shape.Skip(7 * rule.tries);
                    continue;
                }
                for (int k = 0; k < rule.tries; ++k) {
                    const int pz = z + triangle(8), py = y + triangle(4), px = x + triangle(8);
                    shape.Skip(1);
                    if (!v.Near(px, pz, 0) || !v.Air(px, py, pz)) {
                        continue;
                    }
                    const uint16_t below = v.Get(px, py - 1, pz);
                    if (below == id.warpedNylium || below == id.crimsonNylium ||
                        (plant != id.sprouts && below == id.soulSoil)) {
                        v.Set(px, py, pz, plant);
                    }
                }
            }
        }
    }

    void PlaceFungiAndBasalt(View& view, int64_t seed) {
        for (int oz = -1; oz <= 1; ++oz) {
            for (int ox = -1; ox <= 1; ++ox) {
                const int cx = view.chunkX + ox, cz = view.chunkZ + oz;
                const int minX = cx * 16, minZ = cz * 16;
                const uint8_t biome = view.BiomeAt(minX + 8, minZ + 8);
                const auto stream = [&](int step) {
                    return LegacyRandom(LegacyDecorationSeed(seed, minX, minZ) + 4 + 10000ll * step);
                };
                if (biome == kCrimsonForestId || biome == kWarpedForestId) {
                    const bool warped = biome == kWarpedForestId;
                    PlaceFungi(view, seed, cx, cz, warped);
                    PlaceVines(view, stream(9), minX, minZ, warped);
                } else if (biome == kBasaltDeltasId) {
                    PlaceBasaltColumns(view, stream(2), minX, minZ);
                }
            }
        }
    }

    void PlaceSmallPlants(View& view, int64_t seed) {
        const auto level = static_cast<uint32_t>(bedrock::LevelSeed32(seed));
        const auto multipliers = bedrock::LargeFeatureMultipliers(level);
        for (int oz = -1; oz <= 1; ++oz) {
            for (int ox = -1; ox <= 1; ++ox) {
                const int cx = view.chunkX + ox, cz = view.chunkZ + oz;
                const uint32_t base = bedrock::DecorationSeed(level, multipliers, cx, cz);
                for (const PlantRule& rule : kPlantRules) {
                    if (view.HasBiome(cx, cz, rule.biome)) {
                        PlaceRule(view, rule,
                                  bedrock::FeatureRuleSeed(base, bedrock::FeatureRuleHash(rule.name)), cx,
                                  cz);
                    }
                }
            }
        }
    }
}
