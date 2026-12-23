#include "world/level/levelgen/bedrock/BiomeTags.hpp"

#include <algorithm>
#include <initializer_list>
#include <iterator>
#include <utility>

namespace perlin::server::bedrock {
    BiomeTraits::BiomeTraits(const BiomeInfo& biome)
        : name(biome.name), generated(biome.generated), ocean(name.contains("ocean")),
          river(name.contains("river")), swamp(name.contains("swamp")), badlands(name.contains("badlands")),
          snow(name.contains("snowy") || name.contains("frozen") || name == "ice_spikes" || name == "grove" ||
               name == "jagged_peaks"),
          sand(name == "desert" || name.contains("beach") || name == "warm_ocean" ||
               name.contains("lukewarm_ocean")),
          cave(name.contains("caves") || name == "deep_dark"),
          stone(name == "stony_peaks" || name == "stony_shore" || name == "windswept_gravelly_hills"),
          forest(name.contains("forest") || name.contains("taiga") || name.contains("jungle") ||
                 name == "grove" || name == "cherry_grove" || name == "pale_garden") {}

    namespace {
        using Test = bool (*)(const BiomeTraits&);

        bool OneOf(const BiomeTraits& b, std::initializer_list<std::string_view> names) {
            return std::ranges::find(names, b.name) != names.end();
        }

        constexpr std::pair<std::string_view, Test> kTags[] = {
            {"overworld",
             [](const BiomeTraits& b) {
                 return b.generated;
             }},
            {"ocean",
             [](const BiomeTraits& b) {
                 return b.ocean;
             }},
            {"river",
             [](const BiomeTraits& b) {
                 return b.river;
             }},
            {"forest",
             [](const BiomeTraits& b) {
                 return b.forest;
             }},
            {"cold",
             [](const BiomeTraits& b) {
                 return b.snow;
             }},
            {"grassland",
             [](const BiomeTraits& b) {
                 return OneOf(b, {"plains", "sunflower_plains", "meadow"});
             }},
            {"jungle",
             [](const BiomeTraits& b) {
                 return b.name.contains("jungle");
             }},
            {"conifer",
             [](const BiomeTraits& b) {
                 return b.name.contains("taiga") || b.name == "grove";
             }},
            {"birch",
             [](const BiomeTraits& b) {
                 return b.name.contains("birch");
             }},
            {"savanna",
             [](const BiomeTraits& b) {
                 return b.name.contains("savanna");
             }},
            {"swamp",
             [](const BiomeTraits& b) {
                 return b.swamp;
             }},
            {"badlands",
             [](const BiomeTraits& b) {
                 return b.badlands;
             }},
            {"temperate_land",
             [](const BiomeTraits& b) {
                 return b.generated && !b.snow && !b.sand && !b.badlands && !b.ocean && !b.river && !b.cave &&
                        !b.stone && !OneOf(b, {"mushroom_fields", "pale_garden"});
             }},
            {"hostile_overworld",
             [](const BiomeTraits& b) {
                 return b.generated && !OneOf(b, {"mushroom_fields", "deep_dark"});
             }},
            {"horse_land",
             [](const BiomeTraits& b) {
                 return OneOf(b, {"plains", "sunflower_plains"}) || b.name.contains("savanna");
             }},
            {"mountain",
             [](const BiomeTraits& b) {
                 return b.name.contains("peaks") || b.name.contains("windswept") ||
                        OneOf(b, {"snowy_slopes", "grove"});
             }},
            {"tropical_water",
             [](const BiomeTraits& b) {
                 return b.name == "warm_ocean" || b.name.contains("lukewarm_ocean");
             }},
            {"cod_water",
             [](const BiomeTraits& b) {
                 return OneOf(b, {"ocean", "deep_ocean"}) || b.name.contains("cold_ocean") ||
                        b.name.contains("lukewarm_ocean");
             }},
            {"salmon_water",
             [](const BiomeTraits& b) {
                 return b.river || b.name.contains("cold_ocean") || b.name.contains("frozen_ocean");
             }},
            {"oak_woods",
             [](const BiomeTraits& b) {
                 return OneOf(
                     b, {"forest", "flower_forest", "windswept_forest", "dappled_forest", "sparse_jungle"});
             }},
            {"flowers", [](const BiomeTraits& b) {
                 return OneOf(b, {"plains", "sunflower_plains", "flower_forest", "meadow", "cherry_grove"});
             }}};
    }

    std::bitset<256> BiomesTagged(std::string_view tag) {
        const auto known = std::ranges::find(kTags, tag, &std::pair<std::string_view, Test>::first);
        std::bitset<256> biomes;
        for (int i = 0; i < kBiomeTableSize; ++i) {
            const BiomeInfo& biome = kBiomeTable[i];
            if (tag == biome.name || tag == biome.pack ||
                (known != std::end(kTags) && known->second(BiomeTraits(biome)))) {
                biomes.set(static_cast<size_t>(biome.id));
            }
        }
        return biomes;
    }
}
