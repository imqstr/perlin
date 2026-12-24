#pragma once
#include "util/NameTable.hpp"
#include "util/Strings.hpp"
#include "world/item/ItemDefinition.hpp"

#include <array>
#include <cstddef>
#include <cstdint>
#include <string_view>

namespace perlin::items {
    constexpr int toolDurability(Material material) {
        switch (material) {
        case Material::Wooden:
            return 59;
        case Material::Stone:
            return 131;
        case Material::Copper:
            return 190;
        case Material::Iron:
            return 250;
        case Material::Golden:
            return 32;
        case Material::Diamond:
            return 1561;
        case Material::Netherite:
            return 2031;
        default:
            return 0;
        }
    }

    // How much faster than a bare hand a tool of this material digs.
    constexpr float toolSpeed(Material material) {
        switch (material) {
        case Material::Wooden:
            return 2.0f;
        case Material::Stone:
            return 4.0f;
        case Material::Copper:
            return 5.0f;
        case Material::Iron:
            return 6.0f;
        case Material::Diamond:
            return 8.0f;
        case Material::Netherite:
            return 9.0f;
        case Material::Golden:
            return 12.0f;
        default:
            return 1.0f;
        }
    }

    // Compare with blocks::Harvest::level.
    constexpr int toolTier(Material material) {
        switch (material) {
        case Material::Wooden:
        case Material::Golden:
            return 1;
        case Material::Stone:
        case Material::Copper:
            return 2;
        case Material::Iron:
            return 3;
        case Material::Diamond:
        case Material::Netherite:
            return 4;
        default:
            return 0;
        }
    }

    struct ArmorMaterial {
        int durability = 0;
        std::array<int, 4> points{};
    };

    constexpr ArmorMaterial armorMaterial(Material material) {
        switch (material) {
        case Material::Leather:
            return {5, {1, 3, 2, 1}};
        case Material::Copper:
            return {11, {2, 4, 3, 1}};
        case Material::Golden:
            return {7, {2, 5, 3, 1}};
        case Material::Chainmail:
            return {15, {2, 5, 4, 1}};
        case Material::Iron:
            return {15, {2, 6, 5, 2}};
        case Material::Turtle:
            return {25, {2, 0, 0, 0}};
        case Material::Diamond:
            return {33, {3, 8, 6, 3}};
        case Material::Netherite:
            return {37, {3, 8, 6, 3}};
        default:
            return {};
        }
    }

    constexpr ItemDefinition tool(ToolKind kind, Material material) {
        return {.maxDurability = toolDurability(material),
                .maxStack = 1,
                .tool = kind,
                .material = material,
                .yieldsToOffhand = kind == ToolKind::Sword || kind == ToolKind::Pickaxe};
    }

    constexpr ItemDefinition armor(ArmorSlot slot, Material material) {
        constexpr std::array slotDurability{11, 16, 15, 13};
        const ArmorMaterial values = armorMaterial(material);
        const auto piece = static_cast<size_t>(slot);
        return {.maxDurability = values.durability * slotDurability[piece],
                .maxStack = 1,
                .armorPoints = values.points[piece],
                .armorSlot = slot,
                .material = material};
    }

    constexpr ItemDefinition food() {
        return {.useTicks = 32, .useKind = UseKind::Eat};
    }

    constexpr ItemDefinition drink(int maxStack, int useTicks) {
        return {.maxStack = maxStack, .useTicks = useTicks, .useKind = UseKind::Drink, .alwaysEdible = true};
    }

    inline constexpr SpearTiming kWoodenSpear{13, 15, 100, 200, 300};
    inline constexpr SpearTiming kStoneSpear{15, 14, 90, 180, 275};
    inline constexpr SpearTiming kCopperSpear{17, 13, 80, 165, 250};
    inline constexpr SpearTiming kIronSpear{19, 12, 50, 135, 225};
    inline constexpr SpearTiming kGoldenSpear{19, 14, 70, 170, 275};
    inline constexpr SpearTiming kDiamondSpear{21, 10, 60, 130, 200};
    inline constexpr SpearTiming kNetheriteSpear{23, 8, 50, 110, 175};

    constexpr ItemDefinition spear(Material material, int maxDurability, const SpearTiming& timing) {
        return {.maxDurability = maxDurability,
                .maxStack = 1,
                .useTicks = 72000,
                .tool = ToolKind::Spear,
                .material = material,
                .useKind = UseKind::Spear,
                .spear = &timing};
    }

    // Sorted by name. An item that is not here has the default definition or that of its family.
    inline constexpr auto kItems = std::to_array<NameRow<ItemDefinition>>({
        {"apple", food()},
        {"arrow", {.ammunition = Ammunition::Arrow, .allowedInOffhand = true}},
        {"baked_potato", food()},
        {"banner", {.maxStack = 16}},
        {"banner_pattern", {.maxStack = 1}},
        {"beacon", {.rarity = Rarity::Rare}},
        {"bed", {.maxStack = 1}},
        {"beef", food()},
        {"beetroot", food()},
        {"beetroot_soup", {.maxStack = 1, .useTicks = 32, .useKind = UseKind::Eat}},
        {"blue_egg", {.maxStack = 16, .repeatsAirUse = true}},
        {"board", {.maxStack = 16}},
        {"boat", {.maxStack = 1}},
        {"bow",
         {.maxDurability = 384,
          .maxStack = 1,
          .useTicks = 72000,
          .useKind = UseKind::Bow,
          .shoots = Ammunition::Arrow}},
        {"bread", food()},
        {"brown_egg", {.maxStack = 16, .repeatsAirUse = true}},
        {"brush", {.maxDurability = 64, .maxStack = 1, .useKind = UseKind::Brush}},
        {"bucket", {.maxStack = 16}},
        {"bundle", {.maxStack = 1}},
        {"cake_slice", food()},
        {"carrot", food()},
        {"carrot_on_a_stick", {.maxDurability = 26, .javaMaxDurability = 25, .maxStack = 1}},
        {"carved_pumpkin", {.armorSlot = ArmorSlot::Head}},
        {"chain_command_block", {.rarity = Rarity::Epic}},
        {"chainmail_boots", armor(ArmorSlot::Feet, Material::Chainmail)},
        {"chainmail_chestplate", armor(ArmorSlot::Chest, Material::Chainmail)},
        {"chainmail_helmet", armor(ArmorSlot::Head, Material::Chainmail)},
        {"chainmail_leggings", armor(ArmorSlot::Legs, Material::Chainmail)},
        {"charcoal", {.yieldsToOffhand = true}},
        {"chicken", food()},
        {"chorus_fruit", {.useTicks = 32, .useKind = UseKind::Eat, .alwaysEdible = true}},
        {"coal", {.yieldsToOffhand = true}},
        {"cod", food()},
        {"command_block", {.rarity = Rarity::Epic}},
        {"conduit", {.rarity = Rarity::Rare}},
        {"cooked_beef", food()},
        {"cooked_chicken", food()},
        {"cooked_cod", food()},
        {"cooked_mutton", food()},
        {"cooked_porkchop", food()},
        {"cooked_rabbit", food()},
        {"cooked_salmon", food()},
        {"cookie", food()},
        {"copper_axe", tool(ToolKind::Axe, Material::Copper)},
        {"copper_boots", armor(ArmorSlot::Feet, Material::Copper)},
        {"copper_chestplate", armor(ArmorSlot::Chest, Material::Copper)},
        {"copper_helmet", armor(ArmorSlot::Head, Material::Copper)},
        {"copper_hoe", tool(ToolKind::Hoe, Material::Copper)},
        {"copper_leggings", armor(ArmorSlot::Legs, Material::Copper)},
        {"copper_pickaxe", tool(ToolKind::Pickaxe, Material::Copper)},
        {"copper_shovel", tool(ToolKind::Shovel, Material::Copper)},
        {"copper_spear", spear(Material::Copper, 190, kCopperSpear)},
        {"copper_sword", tool(ToolKind::Sword, Material::Copper)},
        {"crossbow",
         {.maxDurability = 464,
          .javaMaxDurability = 465,
          .maxStack = 1,
          .useTicks = 25,
          .useKind = UseKind::Crossbow,
          .shoots = Ammunition::ArrowOrFirework}},
        {"diamond", {.yieldsToOffhand = true}},
        {"diamond_axe", tool(ToolKind::Axe, Material::Diamond)},
        {"diamond_boots", armor(ArmorSlot::Feet, Material::Diamond)},
        {"diamond_chestplate", armor(ArmorSlot::Chest, Material::Diamond)},
        {"diamond_helmet", armor(ArmorSlot::Head, Material::Diamond)},
        {"diamond_hoe", tool(ToolKind::Hoe, Material::Diamond)},
        {"diamond_leggings", armor(ArmorSlot::Legs, Material::Diamond)},
        {"diamond_pickaxe", tool(ToolKind::Pickaxe, Material::Diamond)},
        {"diamond_shovel", tool(ToolKind::Shovel, Material::Diamond)},
        {"diamond_spear", spear(Material::Diamond, 1560, kDiamondSpear)},
        {"diamond_sword", tool(ToolKind::Sword, Material::Diamond)},
        {"dragon_breath", {.rarity = Rarity::Uncommon}},
        {"dragon_egg", {.rarity = Rarity::Epic}},
        {"dried_kelp", {.useTicks = 16, .useKind = UseKind::Eat}},
        {"egg", {.maxStack = 16, .repeatsAirUse = true}},
        {"elytra", {.maxDurability = 432, .maxStack = 1, .armorSlot = ArmorSlot::Chest, .glides = true}},
        {"emerald", {.yieldsToOffhand = true}},
        {"empty_map", {.allowedInOffhand = true}},
        {"enchanted_book", {.maxStack = 1, .rarity = Rarity::Uncommon}},
        {"enchanted_golden_apple",
         {.useTicks = 32, .useKind = UseKind::Eat, .rarity = Rarity::Epic, .alwaysEdible = true}},
        {"ender_eye", {.repeatsAirUse = true}},
        {"ender_pearl", {.maxStack = 16, .repeatsAirUse = true}},
        {"experience_bottle", {.rarity = Rarity::Uncommon, .repeatsAirUse = true}},
        {"filled_map", {.allowedInOffhand = true}},
        {"firework_rocket", {.ammunition = Ammunition::Firework, .allowedInOffhand = true}},
        {"fishing_rod", {.maxDurability = 384, .javaMaxDurability = 64, .maxStack = 1}},
        {"flint_and_steel", {.maxDurability = 64, .maxStack = 1}},
        {"glow_berries", food()},
        {"glow_stick", {.maxDurability = 100, .maxStack = 1}},
        {"goat_horn", {.maxStack = 1, .useTicks = 140, .useKind = UseKind::Horn}},
        {"golden_apple",
         {.useTicks = 32, .useKind = UseKind::Eat, .rarity = Rarity::Rare, .alwaysEdible = true}},
        {"golden_axe", tool(ToolKind::Axe, Material::Golden)},
        {"golden_boots", armor(ArmorSlot::Feet, Material::Golden)},
        {"golden_carrot", food()},
        {"golden_chestplate", armor(ArmorSlot::Chest, Material::Golden)},
        {"golden_helmet", armor(ArmorSlot::Head, Material::Golden)},
        {"golden_hoe", tool(ToolKind::Hoe, Material::Golden)},
        {"golden_leggings", armor(ArmorSlot::Legs, Material::Golden)},
        {"golden_pickaxe", tool(ToolKind::Pickaxe, Material::Golden)},
        {"golden_shovel", tool(ToolKind::Shovel, Material::Golden)},
        {"golden_spear", spear(Material::Golden, 30, kGoldenSpear)},
        {"golden_sword", tool(ToolKind::Sword, Material::Golden)},
        {"heart_of_the_sea", {.rarity = Rarity::Uncommon}},
        {"honey_bottle", drink(16, 40)},
        {"ice_ball", {.maxStack = 16}},
        {"ice_bomb", {.maxStack = 16}},
        {"iron_axe", tool(ToolKind::Axe, Material::Iron)},
        {"iron_boots", armor(ArmorSlot::Feet, Material::Iron)},
        {"iron_chestplate", armor(ArmorSlot::Chest, Material::Iron)},
        {"iron_helmet", armor(ArmorSlot::Head, Material::Iron)},
        {"iron_hoe", tool(ToolKind::Hoe, Material::Iron)},
        {"iron_leggings", armor(ArmorSlot::Legs, Material::Iron)},
        {"iron_pickaxe", tool(ToolKind::Pickaxe, Material::Iron)},
        {"iron_shovel", tool(ToolKind::Shovel, Material::Iron)},
        {"iron_spear", spear(Material::Iron, 250, kIronSpear)},
        {"iron_sword", tool(ToolKind::Sword, Material::Iron)},
        {"jigsaw", {.rarity = Rarity::Epic}},
        {"leather_boots", armor(ArmorSlot::Feet, Material::Leather)},
        {"leather_chestplate", armor(ArmorSlot::Chest, Material::Leather)},
        {"leather_helmet", armor(ArmorSlot::Head, Material::Leather)},
        {"leather_leggings", armor(ArmorSlot::Legs, Material::Leather)},
        {"lingering_potion", {.maxStack = 1, .repeatsAirUse = true}},
        {"mace", {.maxDurability = 500, .maxStack = 1, .tool = ToolKind::Mace, .yieldsToOffhand = true}},
        {"map", {.allowedInOffhand = true}},
        {"medicine", {.maxStack = 1}},
        {"melon_slice", food()},
        {"milk_bucket", drink(1, 32)},
        {"minecart", {.maxStack = 1}},
        {"mushroom_stew", {.maxStack = 1, .useTicks = 32, .useKind = UseKind::Eat}},
        {"music_disc_11", {.maxStack = 1, .rarity = Rarity::Rare}},
        {"music_disc_13", {.maxStack = 1, .rarity = Rarity::Rare}},
        {"music_disc_5", {.maxStack = 1, .rarity = Rarity::Rare}},
        {"music_disc_blocks", {.maxStack = 1, .rarity = Rarity::Rare}},
        {"music_disc_bounce", {.maxStack = 1, .rarity = Rarity::Rare}},
        {"music_disc_cat", {.maxStack = 1, .rarity = Rarity::Rare}},
        {"music_disc_chirp", {.maxStack = 1, .rarity = Rarity::Rare}},
        {"music_disc_creator", {.maxStack = 1, .rarity = Rarity::Rare}},
        {"music_disc_creator_music_box", {.maxStack = 1, .rarity = Rarity::Rare}},
        {"music_disc_far", {.maxStack = 1, .rarity = Rarity::Rare}},
        {"music_disc_flurry", {.maxStack = 1, .rarity = Rarity::Rare}},
        {"music_disc_lava_chicken", {.maxStack = 1, .rarity = Rarity::Rare}},
        {"music_disc_mall", {.maxStack = 1, .rarity = Rarity::Rare}},
        {"music_disc_mellohi", {.maxStack = 1, .rarity = Rarity::Rare}},
        {"music_disc_otherside", {.maxStack = 1, .rarity = Rarity::Rare}},
        {"music_disc_pigstep", {.maxStack = 1, .rarity = Rarity::Rare}},
        {"music_disc_precipice", {.maxStack = 1, .rarity = Rarity::Rare}},
        {"music_disc_relic", {.maxStack = 1, .rarity = Rarity::Rare}},
        {"music_disc_stal", {.maxStack = 1, .rarity = Rarity::Rare}},
        {"music_disc_strad", {.maxStack = 1, .rarity = Rarity::Rare}},
        {"music_disc_tears", {.maxStack = 1, .rarity = Rarity::Rare}},
        {"music_disc_wait", {.maxStack = 1, .rarity = Rarity::Rare}},
        {"music_disc_ward", {.maxStack = 1, .rarity = Rarity::Rare}},
        {"mutton", food()},
        {"nether_star", {.rarity = Rarity::Uncommon}},
        {"netherite_axe", tool(ToolKind::Axe, Material::Netherite)},
        {"netherite_boots", armor(ArmorSlot::Feet, Material::Netherite)},
        {"netherite_chestplate", armor(ArmorSlot::Chest, Material::Netherite)},
        {"netherite_helmet", armor(ArmorSlot::Head, Material::Netherite)},
        {"netherite_hoe", tool(ToolKind::Hoe, Material::Netherite)},
        {"netherite_leggings", armor(ArmorSlot::Legs, Material::Netherite)},
        {"netherite_pickaxe", tool(ToolKind::Pickaxe, Material::Netherite)},
        {"netherite_shovel", tool(ToolKind::Shovel, Material::Netherite)},
        {"netherite_spear", spear(Material::Netherite, 2030, kNetheriteSpear)},
        {"netherite_sword", tool(ToolKind::Sword, Material::Netherite)},
        {"ominous_bottle", drink(64, 32)},
        {"photo_item", {.maxStack = 1}},
        {"poisonous_potato", food()},
        {"porkchop", food()},
        {"portfolio", {.maxStack = 1}},
        {"potato", food()},
        {"potion", drink(1, 32)},
        {"pufferfish", food()},
        {"pumpkin_pie", food()},
        {"rabbit", food()},
        {"rabbit_stew", {.maxStack = 1, .useTicks = 32, .useKind = UseKind::Eat}},
        {"repeating_command_block", {.rarity = Rarity::Epic}},
        {"rotten_flesh", food()},
        {"saddle", {.maxStack = 1}},
        {"salmon", food()},
        {"shears", {.maxDurability = 238, .maxStack = 1, .tool = ToolKind::Shears}},
        {"shield",
         {.maxDurability = 336, .maxStack = 1, .useKind = UseKind::Shield, .allowedInOffhand = true}},
        {"shulker_box", {.maxStack = 1}},
        {"skull", {.armorSlot = ArmorSlot::Head}},
        {"snowball", {.maxStack = 16, .repeatsAirUse = true}},
        {"sparkler", {.maxDurability = 100, .maxStack = 1}},
        {"spectral_arrow", {.ammunition = Ammunition::Arrow, .allowedInOffhand = true}},
        {"spider_eye", food()},
        {"splash_potion", {.maxStack = 1, .repeatsAirUse = true}},
        {"spyglass", {.maxStack = 1, .useTicks = 1200, .useKind = UseKind::Spyglass}},
        {"stick", {.yieldsToOffhand = true}},
        {"stone_axe", tool(ToolKind::Axe, Material::Stone)},
        {"stone_hoe", tool(ToolKind::Hoe, Material::Stone)},
        {"stone_pickaxe", tool(ToolKind::Pickaxe, Material::Stone)},
        {"stone_shovel", tool(ToolKind::Shovel, Material::Stone)},
        {"stone_spear", spear(Material::Stone, 130, kStoneSpear)},
        {"stone_sword", tool(ToolKind::Sword, Material::Stone)},
        {"straw_bed", {.maxStack = 16}},
        {"structure_block", {.rarity = Rarity::Epic}},
        {"suspicious_stew", {.maxStack = 1, .useTicks = 32, .useKind = UseKind::Eat, .alwaysEdible = true}},
        {"sweet_berries", food()},
        {"tipped_arrow", {.ammunition = Ammunition::Arrow, .allowedInOffhand = true}},
        {"totem_of_undying", {.maxStack = 1, .rarity = Rarity::Uncommon, .allowedInOffhand = true}},
        {"trident",
         {.maxDurability = 250,
          .maxStack = 1,
          .useTicks = 72000,
          .tool = ToolKind::Trident,
          .useKind = UseKind::Trident,
          .repeatsAirUse = true}},
        {"tropical_fish", food()},
        {"turtle_helmet", armor(ArmorSlot::Head, Material::Turtle)},
        {"warped_fungus_on_a_stick", {.maxDurability = 100, .maxStack = 1}},
        {"wind_charge", {.repeatsAirUse = true}},
        {"wolf_armor", {.maxDurability = 64, .maxStack = 1}},
        {"wooden_axe", tool(ToolKind::Axe, Material::Wooden)},
        {"wooden_hoe", tool(ToolKind::Hoe, Material::Wooden)},
        {"wooden_pickaxe", tool(ToolKind::Pickaxe, Material::Wooden)},
        {"wooden_shovel", tool(ToolKind::Shovel, Material::Wooden)},
        {"wooden_spear", spear(Material::Wooden, 60, kWoodenSpear)},
        {"wooden_sword", tool(ToolKind::Sword, Material::Wooden)},
        {"writable_book", {.maxStack = 1}},
        {"written_book", {.maxStack = 16}},
    });

    inline constexpr auto kFamilies = std::to_array<NameRow<ItemDefinition>>({
        {"axe", tool(ToolKind::Axe, Material::None)},
        {"banner", {.maxStack = 16}},
        {"banner_pattern", {.maxStack = 1}},
        {"bed", {.maxStack = 1}},
        {"boat", {.maxStack = 1}},
        {"boots", armor(ArmorSlot::Feet, Material::None)},
        {"bucket", {.maxStack = 1}},
        {"bundle", {.maxStack = 1}},
        {"chestplate", armor(ArmorSlot::Chest, Material::None)},
        {"cushion", {.maxStack = 16}},
        {"harness", {.maxStack = 1}},
        {"head", {.armorSlot = ArmorSlot::Head}},
        {"helmet", armor(ArmorSlot::Head, Material::None)},
        {"hoe", tool(ToolKind::Hoe, Material::None)},
        {"horse_armor", {.maxStack = 1}},
        {"ingot", {.yieldsToOffhand = true}},
        {"leggings", armor(ArmorSlot::Legs, Material::None)},
        {"minecart", {.maxStack = 1}},
        {"nautilus_armor", {.maxStack = 1}},
        {"nugget", {.yieldsToOffhand = true}},
        {"pickaxe", tool(ToolKind::Pickaxe, Material::None)},
        {"raft", {.maxStack = 1}},
        {"shovel", tool(ToolKind::Shovel, Material::None)},
        {"shulker_box", {.maxStack = 1}},
        {"sign", {.maxStack = 16}},
        {"skull", {.armorSlot = ArmorSlot::Head}},
        {"spear", {.maxStack = 1, .tool = ToolKind::Spear}},
        {"sword", tool(ToolKind::Sword, Material::None)},
    });

    static_assert(strictlySorted<ItemDefinition>(kItems));
    static_assert(strictlySorted<ItemDefinition>(kFamilies));

    inline constexpr ItemDefinition kPlainItem{};

    // The server defines items outside the "minecraft" namespace; see ServerBlocks::ItemRules.
    constexpr const ItemDefinition& find(std::string_view id) {
        const std::string_view name = str::StripNamespace(id);
        if (name.contains(':')) {
            return kPlainItem;
        }
        if (const auto* item = findByName<ItemDefinition>(kItems, name)) {
            return *item;
        }
        const auto* family = findByEnding<ItemDefinition>(kFamilies, name);
        return family ? *family : kPlainItem;
    }

    // For the tool and the armor slot of the items of a server or a mod, which have no component
    // for them: their name is the only hint.
    constexpr const ItemDefinition& byName(std::string_view id) {
        if (!str::StripNamespace(id).contains(':')) {
            return find(id);
        }
        const auto* family = findByEnding<ItemDefinition>(kFamilies, id);
        return family ? *family : kPlainItem;
    }

    constexpr int bedrockDurability(const ItemDefinition& item) {
        return item.maxDurability;
    }

    constexpr int javaDurability(const ItemDefinition& item) {
        return item.javaMaxDurability > 0 ? item.javaMaxDurability : item.maxDurability;
    }

    constexpr ToolKind toolKind(std::string_view id) {
        return byName(id).tool;
    }

    constexpr bool isAmmoFor(const ItemDefinition& weapon, const ItemDefinition& item) {
        return (static_cast<uint8_t>(weapon.shoots) & static_cast<uint8_t>(item.ammunition)) != 0;
    }

    constexpr bool isConsumed(const ItemDefinition& item) {
        return item.useKind == UseKind::Eat || item.useKind == UseKind::Drink;
    }

    constexpr bool canConsume(const ItemDefinition& item, int hunger) {
        return isConsumed(item) && (hunger < 20 || item.alwaysEdible);
    }

    // Quick Charge may give zero or a negative duration; the game keeps both.
    constexpr int useTicks(const ItemDefinition& item, int quickChargeLevel) {
        if (item.useKind != UseKind::Crossbow || quickChargeLevel <= 0) {
            return item.useTicks;
        }
        return static_cast<int32_t>(static_cast<uint32_t>(item.useTicks) -
                                    uint32_t{5} * static_cast<uint32_t>(quickChargeLevel));
    }
}
