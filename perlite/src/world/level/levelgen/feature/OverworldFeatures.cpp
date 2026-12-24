#include "world/level/levelgen/feature/OverworldFeatures.hpp"

#include "world/level/levelgen/Generator.hpp"
#include "world/level/levelgen/bedrock/BiomeTags.hpp"

#include <algorithm>
#include <iterator>
#include <string>

namespace perlin::server::bedrock {
    namespace {
        using Rule = OverworldFeatures::Rule;

        // The name of a rule seeds its random.
        Rule Underground(std::string_view name, std::string_view biomes, int count, int low, int high,
                         Feature feature) {
            return {FeatureRuleHash(name), BiomesTagged(biomes), count, 1.0,
                    std::pair{low, high},  std::move(feature)};
        }
        Rule OnSurface(std::string_view name, std::string_view biomes, int count, Feature feature,
                       double chance = 1.0) {
            return {FeatureRuleHash(name), BiomesTagged(biomes), count, chance,
                    std::nullopt,          std::move(feature)};
        }

        BlockId Plant(std::string_view name) {
            return Blocks::Get().Id(name);
        }

        std::vector<Rule> UndergroundRules() {
            const Ore gold("gold_ore", 9, 0.5f);
            return {
                Underground("perlite:badlands_extra_gold", "badlands", 20, 32, 128, gold),
                Underground("perlite:coal_ore_overworld_rule", "overworld", 20, 0, 256, Ore("coal_ore", 17)),
                Underground("perlite:copper_ore_overworld_rule", "overworld", 12, -16, 112,
                            Ore("copper_ore", 10)),
                Underground("perlite:diamond_ore_overworld_rule", "overworld", 6, -64, 16,
                            Ore("diamond_ore", 7, 0.5f)),
                Underground("perlite:dripstone", "dripstone_caves", 64, -48, 48, PointedDripstone()),
                Underground("perlite:emerald_ore_mountain_rule", "mountain", 5, -16, 256,
                            Ore("emerald_ore", 3)),
                Underground("perlite:gold_ore_overworld_rule", "overworld", 4, -64, 32, gold),
                Underground("perlite:iron_ore_overworld_rule", "overworld", 14, -64, 72, Ore("iron_ore", 9)),
                Underground("perlite:lapis_ore_overworld_rule", "overworld", 4, -64, 64, Ore("lapis_ore", 7)),
                Underground("perlite:moss", "lush_caves", 48, -48, 48, MossVegetation()),
                Underground("perlite:redstone_ore_overworld_rule", "overworld", 8, -64, 16,
                            Ore("redstone_ore", 8)),
            };
        }

        std::vector<Rule> SurfaceRules() {
            using Soil = PlantPatch::Soil;
            const Tree oak("oak", 4, 7);
            const StackedPlant reeds("reeds", 12, 1, 3, false);
            const Blocks& blocks = Blocks::Get();
            const BlockId ripeBerries = blocks.With(blocks.Id("sweet_berry_bush"), "growth", int32_t{3});
            return {
                OnSurface("perlite:gravel_ocean", "ocean", 2, SedimentDisk("gravel", 6, 2)),
                OnSurface("perlite:clay_river", "river", 2, SedimentDisk("clay", 4, 1)),
                OnSurface("perlite:sand_ocean", "ocean", 2, SedimentDisk("sand", 7, 2)),
                OnSurface("perlite:acacia_tree_savanna", "savanna", 2, Tree("acacia", 5, 8)),
                OnSurface("perlite:bamboo_bamboo_jungle", "bamboo_jungle", 18,
                          StackedPlant("bamboo", 1, 3, 9, true)),
                OnSurface("perlite:birch_tree_birch", "birch", 6, Tree("birch", 5, 7)),
                OnSurface("perlite:brown_mushroom_conifer", "conifer", 3,
                          PlantPatch(Plant("brown_mushroom"), 1, Soil::Any), 0.3),
                OnSurface("perlite:cactus_desert", "desert", 7, StackedPlant("cactus", 8, 1, 3, false)),
                OnSurface("perlite:cherry_tree_cherry_grove", "cherry_grove", 5, Tree("cherry", 5, 8)),
                OnSurface("perlite:dark_oak_tree_dark_forest", "dark_forest", 7, Tree("dark_oak", 5, 8)),
                OnSurface("perlite:dead_bush_desert", "desert", 5,
                          PlantPatch(Plant("deadbush"), 1, Soil::Dry)),
                OnSurface("perlite:firefly_bush_cluster_swamp", "swamp", 4,
                          PlantPatch(Plant("firefly_bush"), 12, Soil::Fertile), 0.4),
                OnSurface("perlite:huge_mushroom_mushroom_fields", "mushroom_fields", 8, HugeMushroom()),
                OnSurface("perlite:jungle_tree_jungle", "jungle", 8, Tree("jungle", 7, 13)),
                OnSurface("perlite:kelp_ocean", "ocean", 12, Kelp()),
                OnSurface("perlite:leaf_litter_oak_woods", "oak_woods", 12, LeafLitter()),
                OnSurface("perlite:melon_jungle", "jungle", 3,
                          PlantPatch(Plant("melon_block"), 32, Soil::Fertile), 0.25),
                OnSurface("perlite:oak_grassland", "grassland", 1, oak, 0.12),
                OnSurface("perlite:oak_tree_oak_woods", "oak_woods", 5, oak),
                OnSurface("perlite:pickle_warm_ocean", "warm_ocean", 8, SeaPickles()),
                OnSurface("perlite:pumpkin_grassland", "grassland", 3,
                          PlantPatch(Plant("pumpkin"), 32, Soil::Fertile), 0.08),
                OnSurface("perlite:red_mushroom_dark_forest", "dark_forest", 3,
                          PlantPatch(Plant("red_mushroom"), 1, Soil::Any), 0.25),
                OnSurface("perlite:reeds_river", "river", 6, reeds),
                OnSurface("perlite:reeds_swamp", "swamp", 6, reeds),
                OnSurface("perlite:seagrass_ocean", "ocean", 30, Seagrass()),
                OnSurface("perlite:seagrass_river", "river", 10, Seagrass()),
                OnSurface("perlite:spruce_tree_conifer", "conifer", 8, Tree("spruce", 6, 12, true)),
                OnSurface("perlite:sweet_berry_bush_conifer", "conifer", 6,
                          PlantPatch(ripeBerries, 1, Soil::Fertile), 0.3),
            };
        }

        std::vector<Rule> FlowerRules() {
            return {
                OnSurface("perlite:allium_flower_forest", "flower_forest", 4, Flower("allium")),
                OnSurface("perlite:azure_bluet_flowers", "flowers", 4, Flower("azure_bluet")),
                OnSurface("perlite:blue_orchid_swamp", "swamp", 5, Flower("blue_orchid")),
                OnSurface("perlite:cornflower_flowers", "flowers", 3, Flower("cornflower")),
                OnSurface("perlite:dandelion_grassland", "grassland", 4, Flower("dandelion")),
                OnSurface("perlite:fern_conifer", "conifer", 8, Flower("fern")),
                OnSurface("perlite:lily_of_the_valley_forest", "forest", 2, Flower("lily_of_the_valley")),
                OnSurface("perlite:oxeye_daisy_flowers", "flowers", 4, Flower("oxeye_daisy")),
                OnSurface("perlite:poppy_temperate_land", "temperate_land", 3, Flower("poppy")),
                OnSurface("perlite:short_grass_temperate_land", "temperate_land", 22, Flower("short_grass")),
            };
        }
    }

    // Features of one source chunk.
    struct SourcePass {
        RegionView& view;
        ChunkPos source;
        uint32_t seed;

        uint8_t BiomeAt(const Rule& rule, const IVec3& p) const {
            const ChunkColumn& column = view.Raw(p.x, p.z);
            return rule.heights ? column.BlockNetBiome(p.x & 15, p.y, p.z & 15)
                                : column.NetBiome(p.x & 15, p.z & 15);
        }

        void Run(const Rule& rule, uint8_t biome) {
            const uint32_t ruleSeed = FeatureRuleSeed(seed, rule.salt);
            MersenneTwister scatter(ruleSeed);
            if (rule.chance < 1.0 && scatter.NextFloat() >= rule.chance) {
                return;
            }
            std::optional<MersenneTwister> shape;
            for (int i = 0; i < rule.count; ++i) {
                IVec3 p;
                p.x = source.x * 16 + scatter.NextInt(16);
                p.z = source.z * 16 + scatter.NextInt(16);
                p.y = rule.heights
                          ? rule.heights->first + scatter.NextInt(rule.heights->second - rule.heights->first)
                          : view.Surface(p.x, p.z);
                if (BiomeAt(rule, p) != biome) {
                    continue;
                }
                if (!shape) {
                    shape.emplace(ruleSeed);
                }
                std::visit(
                    [&](const auto& feature) {
                        feature.Place(view, p, *shape);
                    },
                    rule.feature);
            }
        }
    };

    OverworldFeatures::OverworldFeatures(int64_t worldSeed)
        : seed(static_cast<uint32_t>(worldSeed)), water(Blocks::Get().Id("water")),
          multipliers(LargeFeatureMultipliers(seed)), rules(UndergroundRules()) {
        passEnds[0] = rules.size();
        std::ranges::move(SurfaceRules(), std::back_inserter(rules));
        passEnds[1] = rules.size();
        std::ranges::move(FlowerRules(), std::back_inserter(rules));
        passEnds[2] = rules.size();
    }

    SourceBlocks OverworldFeatures::BlocksOf(ChunkPos source, ChunkPos center,
                                             const ChunkColumn* const region[], RawSurface& surface) const {
        RegionView view(center, source, region, surface);
        SourcePass pass{view, source, DecorationSeed(seed, multipliers, source.x, source.z)};
        const auto biomes =
            region[DecorationSlot(source.x - center.x, source.z - center.z)]->DecorationBiomes();
        size_t first = 0;
        for (const size_t end : passEnds) {
            for (const uint8_t biome : biomes) {
                for (size_t i = first; i < end; ++i) {
                    if (rules[i].biomes.test(biome)) {
                        pass.Run(rules[i], biome);
                    }
                }
            }
            first = end;
        }
        return view.TakeBlocks();
    }

    void OverworldFeatures::Decorate(ChunkPos pos, const ChunkColumn* const region[],
                                     ChunkColumn& out) const {
        RawSurface surface(pos, region);
        for (int dz = -1; dz <= 1; ++dz) {
            for (int dx = -1; dx <= 1; ++dx) {
                const ChunkPos source{pos.x + dx, pos.z + dz};
                const auto written = sources.Get(source.x, source.z, [&] {
                    return BlocksOf(source, pos, region, surface);
                });
                for (const auto& [y, x, z, block] : written->chunks[SourceBlocks::Slot(-dx, -dz)]) {
                    out.Set(x, y, z, Blocks::Runtime(block));
                    const uint16_t liquid = (block & kFloodedBit) ? water : BlockRegistry::kAir;
                    if (out.GetLiquid(x, y, z) != liquid) {
                        out.SetLiquid(x, y, z, liquid);
                    }
                }
            }
        }
    }
}
