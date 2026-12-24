#pragma once
#include <string_view>
#include <cstdint>
#include <string>

namespace perlin::server::container {
    constexpr int64_t BlockKey(int x, int y, int z, int dimension) {
        return static_cast<int64_t>((static_cast<uint64_t>(x) & 0x3FFFFFFull) << 38 |
                                    (static_cast<uint64_t>(z) & 0x3FFFFFFull) << 12 |
                                    static_cast<uint64_t>(dimension & 3) << 10 |
                                    static_cast<uint64_t>((y + 512) & 1023));
    }
    // The numbers are used by the inventory protocol of the stations.
    enum Kind : int {
        None = -1,
        Chest = 0,
        Barrel = 1,
        Furnace = 2,
        BlastFurnace = 3,
        Smoker = 4,
        Workbench = 5,
        Stonecutter = 6,
        SmithingTable = 7,
        Grindstone = 8,
        Loom = 9,
        Cartography = 10,
        Anvil = 11,
        Enchanting = 12,
        BrewingStand = 13,
        Campfire = 14,
        Hopper = 15,
        Dropper = 16,
        Dispenser = 17,
        Shulker = 18,
        EnderChest = 19,
        Crafter = 20,
        KindCount
    };
    // The kind of container a block is, or None.
    int KindOf(const std::string& blockName);
    // A shulker box as an item.
    bool ShulkerItem(int16_t item);
    constexpr bool ShulkerName(std::string_view name) {
        return name.ends_with("_shulker_box") || name == "minecraft:shulker_box" || name == "shulker_box";
    }
    // Works by itself: hoppers, droppers, dispensers and crafters.
    constexpr bool Automation(int kind) {
        return (kind >= Hopper && kind <= Dispenser) || kind == Crafter;
    }
    constexpr bool Cooks(int kind) {
        return kind >= Furnace && kind <= Smoker;
    }
    // Keeps its items in the block.
    constexpr bool Persistent(int kind) {
        return kind == Chest || kind == Barrel || Cooks(kind) || kind == BrewingStand || kind == Campfire ||
               Automation(kind) || kind == Shulker;
    }
    constexpr bool GeneralStorage(int kind) {
        return kind == Chest || kind == Barrel || Automation(kind) || kind == Shulker || kind == EnderChest;
    }
}
