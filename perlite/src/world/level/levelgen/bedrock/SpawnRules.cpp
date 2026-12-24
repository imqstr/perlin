#include "world/level/levelgen/bedrock/SpawnRules.hpp"

#include "world/level/levelgen/bedrock/BiomeTags.hpp"

#include <algorithm>

namespace perlin::server::bedrock {
    namespace {
        using Category = SpawnRules::Category;
        using Range = SpawnRules::Range;

        constexpr std::string_view kPasture[] = {"minecraft:grass_block", "minecraft:podzol",
                                                 "minecraft:snow", "minecraft:snow_layer"};
        constexpr std::string_view kDesert[] = {"minecraft:sand", "minecraft:sandstone"};
        constexpr std::string_view kMycelium[] = {"minecraft:mycelium"};
        constexpr std::string_view kMountain[] = {"minecraft:grass_block", "minecraft:stone",
                                                  "minecraft:snow", "minecraft:snow_layer"};
        constexpr std::string_view kBadlands[] = {"minecraft:red_sand", "minecraft:hardened_clay",
                                                  "minecraft:terracotta", "minecraft:grass_block"};
        constexpr std::string_view kIce[] = {"minecraft:grass_block", "minecraft:snow",
                                             "minecraft:snow_layer", "minecraft:ice", "minecraft:packed_ice"};

        struct Place {
            bool surface, underground, water;
        };
        constexpr Place kOpen{true, false, false}, kAnywhere{true, true, false}, kCaves{false, true, false},
            kWater{true, true, true}, kDeepWater{false, true, true};

        struct Entry {
            std::string_view type;
            Category category;
            std::string_view biomes;
            int weight, minCount, maxCount;
            Range brightness, heights;
            Place place;
            std::span<const std::string_view> ground;
        };
        // In the order the weighted pick goes through them.
        constexpr Entry kEntries[] = {
            {"armadillo", Category::Creature, "savanna", 4, 1, 3, {9, 15}, {-64, 319}, kOpen, kPasture},
            {"armadillo", Category::Creature, "badlands", 4, 1, 3, {9, 15}, {-64, 319}, kOpen, kBadlands},
            {"bat", Category::Ambient, "hostile_overworld", 10, 1, 2, {0, 7}, {-64, 63}, kCaves, {}},
            {"bogged", Category::Monster, "swamp", 40, 1, 3, {0, 7}, {-64, 319}, kAnywhere, {}},
            {"chicken", Category::Creature, "temperate_land", 10, 2, 4, {9, 15}, {-64, 319}, kOpen, kPasture},
            {"cod", Category::Water, "cod_water", 12, 3, 6, {0, 15}, {30, 63}, kWater, {}},
            {"cow", Category::Creature, "temperate_land", 8, 2, 4, {9, 15}, {-64, 319}, kOpen, kPasture},
            {"creeper", Category::Monster, "hostile_overworld", 80, 1, 3, {0, 7}, {-64, 319}, kAnywhere, {}},
            {"dolphin", Category::Water, "tropical_water", 4, 1, 2, {0, 15}, {45, 63}, kWater, {}},
            {"donkey", Category::Creature, "horse_land", 2, 1, 3, {9, 15}, {-64, 319}, kOpen, kPasture},
            {"drowned", Category::Monster, "ocean", 8, 1, 2, {0, 7}, {-64, 63}, kWater, {}},
            {"drowned", Category::Monster, "river", 12, 1, 2, {0, 7}, {-64, 63}, kWater, {}},
            {"enderman", Category::Monster, "hostile_overworld", 10, 1, 2, {0, 7}, {-64, 319}, kAnywhere, {}},
            {"fox", Category::Creature, "conifer", 8, 1, 3, {9, 15}, {-64, 319}, kOpen, kPasture},
            {"frog", Category::Water, "swamp", 5, 1, 3, {0, 15}, {50, 80}, kWater, {}},
            {"glow_squid", Category::Water, "hostile_overworld", 10, 2, 4, {0, 0}, {-64, 30}, kDeepWater, {}},
            {"goat", Category::Creature, "mountain", 5, 1, 3, {9, 15}, {80, 319}, kOpen, kMountain},
            {"horse", Category::Creature, "horse_land", 5, 2, 4, {9, 15}, {-64, 319}, kOpen, kPasture},
            {"husk", Category::Monster, "desert", 80, 1, 3, {0, 7}, {-64, 319}, kAnywhere, {}},
            {"llama", Category::Creature, "savanna", 4, 2, 4, {9, 15}, {-64, 319}, kOpen, kPasture},
            {"llama", Category::Creature, "windswept_hills", 4, 2, 4, {9, 15}, {-64, 319}, kOpen, kPasture},
            {"mooshroom",
             Category::Creature,
             "mushroom_fields",
             8,
             2,
             4,
             {9, 15},
             {-64, 319},
             kOpen,
             kMycelium},
            {"ocelot", Category::Creature, "jungle", 3, 1, 2, {9, 15}, {-64, 319}, kOpen, kPasture},
            {"parrot", Category::Creature, "jungle", 4, 1, 2, {9, 15}, {-64, 319}, kOpen, kPasture},
            {"pig", Category::Creature, "temperate_land", 10, 2, 4, {9, 15}, {-64, 319}, kOpen, kPasture},
            {"polar_bear", Category::Creature, "snowy_plains", 2, 1, 2, {9, 15}, {-64, 319}, kOpen, kIce},
            {"pufferfish", Category::Water, "tropical_water", 8, 1, 3, {0, 15}, {30, 63}, kWater, {}},
            {"rabbit", Category::Creature, "desert", 4, 2, 3, {9, 15}, {-64, 319}, kOpen, kDesert},
            {"rabbit", Category::Creature, "cold", 8, 2, 3, {9, 15}, {-64, 319}, kOpen, kPasture},
            {"rabbit", Category::Creature, "flowers", 4, 2, 3, {9, 15}, {-64, 319}, kOpen, kPasture},
            {"salmon", Category::Water, "salmon_water", 12, 2, 5, {0, 15}, {30, 63}, kWater, {}},
            {"sheep", Category::Creature, "temperate_land", 12, 2, 4, {9, 15}, {-64, 319}, kOpen, kPasture},
            {"skeleton", Category::Monster, "hostile_overworld", 80, 1, 4, {0, 7}, {-64, 319}, kAnywhere, {}},
            {"spider", Category::Monster, "hostile_overworld", 80, 1, 3, {0, 7}, {-64, 319}, kAnywhere, {}},
            {"squid", Category::Water, "ocean", 10, 1, 4, {0, 15}, {30, 63}, kWater, {}},
            {"squid", Category::Water, "river", 6, 1, 3, {0, 15}, {30, 63}, kWater, {}},
            {"stray", Category::Monster, "snowy_plains", 65, 1, 3, {0, 7}, {-64, 319}, kAnywhere, {}},
            {"tropicalfish", Category::Water, "tropical_water", 18, 3, 8, {0, 15}, {30, 63}, kWater, {}},
            {"witch", Category::Monster, "hostile_overworld", 5, 1, 1, {0, 7}, {-64, 319}, kAnywhere, {}},
            {"wolf", Category::Creature, "conifer", 5, 2, 4, {9, 15}, {-64, 319}, kOpen, kPasture},
            {"zombie", Category::Monster, "hostile_overworld", 100, 1, 4, {0, 7}, {-64, 319}, kAnywhere, {}},
        };
    }

    SpawnRules::SpawnRules() {
        for (const Entry& e : kEntries) {
            const auto biomes = BiomesTagged(e.biomes);
            for (size_t id = 0; id < byBiome.size(); ++id) {
                if (biomes.test(id)) {
                    byBiome[id].push_back(rules.size());
                }
            }
            rules.push_back({"minecraft:" + std::string(e.type), e.category, e.weight, e.minCount, e.maxCount,
                             e.brightness, e.heights, e.place.surface, e.place.underground, e.place.water,
                             e.ground});
        }
    }

    std::span<const size_t> SpawnRules::Candidates(int netBiome) const {
        if (netBiome < 0 || netBiome >= static_cast<int>(byBiome.size())) {
            return {};
        }
        return byBiome[static_cast<size_t>(netBiome)];
    }

    bool SpawnRules::Rule::Matches(const Context& ctx) const {
        return underwater == ctx.underwater && (ctx.surface ? onSurface : underground) &&
               (category != Category::Monster || ctx.difficulty != 0) &&
               brightness.Contains(ctx.brightness) && heights.Contains(ctx.y) &&
               (ground.empty() || std::ranges::find(ground, ctx.ground) != ground.end());
    }
}
