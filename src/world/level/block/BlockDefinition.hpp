#pragma once
#include "util/NameTable.hpp"
#include "util/Strings.hpp"

#include <array>
#include <cstdint>
#include <string_view>

namespace perlin::blocks {
    enum class AmbientParticles : uint8_t { None, Torch, SoulTorch, RedstoneTorch, Lava, Fire, BubbleColumn };

    struct BlockDefinition {
        bool replaceable = false;
        bool interactive = false;
        bool needsSupportBelow = false;
        bool breaksWholeStack = false;
        AmbientParticles ambient = AmbientParticles::None;
    };

    // Sorted by name. A block that is not here has the default definition or that of its family.
    inline constexpr auto kBlocks = std::to_array<NameRow<BlockDefinition>>({
        {"activator_rail", {.needsSupportBelow = true}},
        {"air", {.replaceable = true}},
        {"allium", {.needsSupportBelow = true}},
        {"anvil", {.interactive = true}},
        {"azure_bluet", {.needsSupportBelow = true}},
        {"bamboo", {.needsSupportBelow = true, .breaksWholeStack = true}},
        {"barrel", {.interactive = true}},
        {"beacon", {.interactive = true}},
        {"bed", {.interactive = true}},
        {"beetroot", {.needsSupportBelow = true}},
        {"bell", {.interactive = true}},
        {"blast_furnace", {.interactive = true}},
        {"blue_orchid", {.needsSupportBelow = true}},
        {"brewing_stand", {.interactive = true}},
        {"brown_mushroom", {.needsSupportBelow = true}},
        {"bubble_column", {.replaceable = true, .ambient = AmbientParticles::BubbleColumn}},
        {"bush", {.needsSupportBelow = true}},
        {"cactus", {.needsSupportBelow = true, .breaksWholeStack = true}},
        {"cake", {.interactive = true}},
        {"carrots", {.needsSupportBelow = true}},
        {"cartography_table", {.interactive = true}},
        {"cave_vines", {.needsSupportBelow = true}},
        {"chest", {.interactive = true}},
        {"chipped_anvil", {.interactive = true}},
        {"comparator", {.needsSupportBelow = true}},
        {"composter", {.interactive = true}},
        {"copper_torch", {.needsSupportBelow = true, .ambient = AmbientParticles::Torch}},
        {"cornflower", {.needsSupportBelow = true}},
        {"crafter", {.interactive = true}},
        {"crafting_table", {.interactive = true}},
        {"crimson_roots", {.replaceable = true}},
        {"damaged_anvil", {.interactive = true}},
        {"dandelion", {.needsSupportBelow = true}},
        {"daylight_detector", {.interactive = true}},
        {"daylight_detector_inverted", {.interactive = true}},
        {"dead_bush", {.replaceable = true, .needsSupportBelow = true}},
        {"deadbush", {.replaceable = true, .needsSupportBelow = true}},
        {"detector_rail", {.needsSupportBelow = true}},
        {"dispenser", {.interactive = true}},
        {"double_plant", {.needsSupportBelow = true, .breaksWholeStack = true}},
        {"dropper", {.interactive = true}},
        {"enchanting_table", {.interactive = true}},
        {"fence_gate", {.interactive = true}},
        {"fern", {.replaceable = true, .needsSupportBelow = true}},
        {"fire", {.replaceable = true, .ambient = AmbientParticles::Fire}},
        {"firefly_bush", {.needsSupportBelow = true}},
        {"flowing_lava", {.replaceable = true, .ambient = AmbientParticles::Lava}},
        {"flowing_water", {.replaceable = true}},
        {"frogspawn", {.needsSupportBelow = true}},
        {"furnace", {.interactive = true}},
        {"glow_lichen", {.replaceable = true}},
        {"golden_rail", {.needsSupportBelow = true}},
        {"grindstone", {.interactive = true}},
        {"hanging_roots", {.replaceable = true, .needsSupportBelow = true}},
        {"hopper", {.interactive = true}},
        {"iron_door", {.needsSupportBelow = true, .breaksWholeStack = true}},
        {"iron_trapdoor", {}},
        {"jukebox", {.interactive = true}},
        {"large_fern", {.replaceable = true, .needsSupportBelow = true, .breaksWholeStack = true}},
        {"lava", {.replaceable = true, .ambient = AmbientParticles::Lava}},
        {"leaf_litter", {.replaceable = true, .needsSupportBelow = true}},
        {"lectern", {.interactive = true}},
        {"lever", {.interactive = true}},
        {"lilac", {.needsSupportBelow = true, .breaksWholeStack = true}},
        {"lily_of_the_valley", {.needsSupportBelow = true}},
        {"lily_pad", {.needsSupportBelow = true}},
        {"lit_blast_furnace", {.interactive = true}},
        {"lit_furnace", {.interactive = true}},
        {"lit_smoker", {.interactive = true}},
        {"loom", {.interactive = true}},
        {"melon_stem", {.needsSupportBelow = true}},
        {"nether_sprouts", {.replaceable = true}},
        {"nether_wart", {.needsSupportBelow = true}},
        {"noteblock", {.interactive = true}},
        {"oxeye_daisy", {.needsSupportBelow = true}},
        {"peony", {.needsSupportBelow = true, .breaksWholeStack = true}},
        {"pink_petals", {.needsSupportBelow = true}},
        {"pitcher_crop", {.needsSupportBelow = true}},
        {"pitcher_plant", {.needsSupportBelow = true, .breaksWholeStack = true}},
        {"poppy", {.needsSupportBelow = true}},
        {"potatoes", {.needsSupportBelow = true}},
        {"powered_comparator", {.interactive = true, .needsSupportBelow = true}},
        {"powered_repeater", {.interactive = true, .needsSupportBelow = true}},
        {"pumpkin_stem", {.needsSupportBelow = true}},
        {"rail", {.needsSupportBelow = true}},
        {"red_flower", {.needsSupportBelow = true}},
        {"red_mushroom", {.needsSupportBelow = true}},
        {"red_shrub", {.replaceable = true}},
        {"redstone_torch", {.needsSupportBelow = true, .ambient = AmbientParticles::RedstoneTorch}},
        {"redstone_wire", {.needsSupportBelow = true}},
        {"reeds", {.needsSupportBelow = true, .breaksWholeStack = true}},
        {"repeater", {.needsSupportBelow = true}},
        {"rose_bush", {.needsSupportBelow = true, .breaksWholeStack = true}},
        {"sapling", {.needsSupportBelow = true}},
        {"seagrass", {.replaceable = true, .needsSupportBelow = true}},
        {"short_dry_grass", {.needsSupportBelow = true}},
        {"short_grass", {.replaceable = true, .needsSupportBelow = true}},
        {"shulker_box", {.interactive = true}},
        {"smithing_table", {.interactive = true}},
        {"smoker", {.interactive = true}},
        {"snow", {.needsSupportBelow = true}},
        {"snow_layer", {.needsSupportBelow = true}},
        {"soul_fire", {.replaceable = true}},
        {"soul_torch", {.needsSupportBelow = true, .ambient = AmbientParticles::SoulTorch}},
        {"stonecutter_block", {.interactive = true}},
        {"structure_void", {.replaceable = true}},
        {"sugar_cane", {.needsSupportBelow = true, .breaksWholeStack = true}},
        {"sunflower", {.needsSupportBelow = true, .breaksWholeStack = true}},
        {"sweet_berry_bush", {.needsSupportBelow = true}},
        {"tall_dry_grass", {.needsSupportBelow = true, .breaksWholeStack = true}},
        {"tall_grass", {.replaceable = true, .needsSupportBelow = true, .breaksWholeStack = true}},
        {"tallgrass", {.replaceable = true}},
        {"torch", {.needsSupportBelow = true, .ambient = AmbientParticles::Torch}},
        {"torchflower", {.needsSupportBelow = true}},
        {"torchflower_crop", {.needsSupportBelow = true}},
        {"trapdoor", {.interactive = true}},
        {"unpowered_comparator", {.interactive = true, .needsSupportBelow = true}},
        {"unpowered_repeater", {.interactive = true, .needsSupportBelow = true}},
        {"vine", {.replaceable = true}},
        {"warped_roots", {.replaceable = true}},
        {"water", {.replaceable = true}},
        {"waterlily", {.needsSupportBelow = true}},
        {"wheat", {.needsSupportBelow = true}},
        {"wildflowers", {.needsSupportBelow = true}},
        {"wither_rose", {.needsSupportBelow = true}},
        {"yellow_flower", {.needsSupportBelow = true}},
    });

    inline constexpr auto kFamilies = std::to_array<NameRow<BlockDefinition>>({
        {"banner", {.needsSupportBelow = true}},
        {"bed", {.interactive = true}},
        {"button", {.interactive = true}},
        {"candle", {.needsSupportBelow = true}},
        {"candle_cake", {.needsSupportBelow = true}},
        {"carpet", {.needsSupportBelow = true}},
        {"chest", {.interactive = true}},
        {"door", {.interactive = true, .needsSupportBelow = true, .breaksWholeStack = true}},
        {"fence_gate", {.interactive = true}},
        {"pressure_plate", {.needsSupportBelow = true}},
        {"sapling", {.needsSupportBelow = true}},
        {"shulker_box", {.interactive = true}},
        {"sign", {.needsSupportBelow = true}},
        {"trapdoor", {.interactive = true}},
        {"tulip", {.needsSupportBelow = true}},
    });

    static_assert(strictlySorted<BlockDefinition>(kBlocks));
    static_assert(strictlySorted<BlockDefinition>(kFamilies));

    inline constexpr BlockDefinition kPlainBlock{};

    // The block of a server belongs to a family too: "example:oak_door" opens like a door.
    constexpr const BlockDefinition& find(std::string_view id) {
        const std::string_view name = str::StripNamespace(id);
        if (const auto* block = findByName<BlockDefinition>(kBlocks, name)) {
            return *block;
        }
        const auto* family = findByEnding<BlockDefinition>(kFamilies, name);
        return family ? *family : kPlainBlock;
    }
}
