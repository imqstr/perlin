#include "world/level/levelgen/GeneratorBiomes.hpp"

namespace perlin::server {
    const std::array<GeneratorBiome, 66> kGeneratorBiomes = {{
        {"mushroom_fields", "mushroom_island", 14},
        {"deep_frozen_ocean", "deep_frozen_ocean", 47},
        {"frozen_ocean", "frozen_ocean", 46},
        {"deep_cold_ocean", "deep_cold_ocean", 45},
        {"cold_ocean", "cold_ocean", 44},
        {"deep_ocean", "deep_ocean", 24},
        {"ocean", "ocean", 0},
        {"deep_lukewarm_ocean", "deep_lukewarm_ocean", 43},
        {"lukewarm_ocean", "lukewarm_ocean", 42},
        {"warm_ocean", "warm_ocean", 40},
        {"stony_shore", "stone_beach", 25},
        {"swamp", "swampland", 6},
        {"mangrove_swamp", "mangrove_swamp", 191},
        {"snowy_slopes", "snowy_slopes", 184},
        {"snowy_plains", "ice_plains", 12},
        {"snowy_beach", "cold_beach", 26},
        {"windswept_gravelly_hills", "extreme_hills_mutated", 131},
        {"grove", "grove", 185},
        {"windswept_hills", "extreme_hills", 3},
        {"snowy_taiga", "cold_taiga", 30},
        {"windswept_forest", "extreme_hills_plus_trees", 34},
        {"taiga", "taiga", 5},
        {"plains", "plains", 1},
        {"meadow", "meadow", 186},
        {"beach", "beach", 16},
        {"forest", "forest", 4},
        {"old_growth_spruce_taiga", "redwood_taiga_mutated", 160},
        {"flower_forest", "flower_forest", 132},
        {"birch_forest", "birch_forest", 27},
        {"dark_forest", "roofed_forest", 29},
        {"pale_garden", "pale_garden", 193},
        {"savanna_plateau", "savanna_plateau", 36},
        {"savanna", "savanna", 35},
        {"jungle", "jungle", 21},
        {"badlands", "mesa", 37},
        {"desert", "desert", 2},
        {"wooded_badlands", "mesa_plateau_stone", 38},
        {"jagged_peaks", "jagged_peaks", 182},
        {"stony_peaks", "stony_peaks", 189},
        {"frozen_river", "frozen_river", 11},
        {"river", "river", 7},
        {"ice_spikes", "ice_plains_spikes", 140},
        {"dappled_forest", "dappled_forest", 195},
        {"old_growth_pine_taiga", "mega_taiga", 32},
        {"sunflower_plains", "sunflower_plains", 129},
        {"old_growth_birch_forest", "birch_forest_mutated", 155},
        {"sparse_jungle", "jungle_edge", 23},
        {"bamboo_jungle", "bamboo_jungle", 48},
        {"eroded_badlands", "mesa_bryce", 165},
        {"windswept_savanna", "savanna_mutated", 163},
        {"cherry_grove", "cherry_grove", 192},
        {"frozen_peaks", "frozen_peaks", 183},
        {"dripstone_caves", "dripstone_caves", 188},
        {"lush_caves", "lush_caves", 187},
        {"sulfur_caves", "sulfur_caves", 194},
        {"deep_dark", "deep_dark", 190},
        {"nether_wastes", "hell", 8},
        {"soul_sand_valley", "soulsand_valley", 178},
        {"crimson_forest", "crimson_forest", 179},
        {"warped_forest", "warped_forest", 180},
        {"basalt_deltas", "basalt_deltas", 181},
        {"the_end", "the_end", 9},
        {"end_highlands", "the_end", 9},
        {"end_midlands", "the_end", 9},
        {"small_end_islands", "the_end", 9},
        {"end_barrens", "the_end", 9},
    }};

    int GeneratorBiomeIndex(std::string_view name) {
        for (size_t i = 0; i < kGeneratorBiomes.size(); ++i) {
            if (name == kGeneratorBiomes[i].name) {
                return static_cast<int>(i);
            }
        }
        return -1;
    }

    uint8_t GeneratorBiomeOf(uint8_t networkId) {
        static const std::array<uint8_t, 256> indices = [] {
            std::array<uint8_t, 256> result;
            result.fill(static_cast<uint8_t>(GeneratorBiomeIndex("plains")));
            for (size_t i = kGeneratorBiomes.size(); i-- > 0;) {
                result[kGeneratorBiomes[i].id] = static_cast<uint8_t>(i);
            }
            return result;
        }();
        return indices[networkId];
    }
}
