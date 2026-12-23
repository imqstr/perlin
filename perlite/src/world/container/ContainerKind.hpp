#pragma once
#include <string_view>
#include <cstdint>

namespace perlin::server::container {
    constexpr int64_t BlockKey(int x, int y, int z, int dimension) {
        return static_cast<int64_t>((static_cast<uint64_t>(x) & 0x3FFFFFFull) << 38 |
                                    (static_cast<uint64_t>(z) & 0x3FFFFFFull) << 12 |
                                    static_cast<uint64_t>(dimension & 3) << 10 |
                                    static_cast<uint64_t>((y + 512) & 1023));
    }
    // Preserve the existing station identifiers used by the inventory protocol.
    constexpr int Hopper = 15, Dropper = 16, Dispenser = 17, Shulker = 18, EnderChest = 19, Crafter = 20;
    constexpr bool ShulkerName(std::string_view name) {
        return name.ends_with("_shulker_box") || name == "minecraft:shulker_box" || name == "shulker_box";
    }
    constexpr bool Automation(int kind) {
        return (kind >= Hopper && kind <= Dispenser) || kind == Crafter;
    }
    constexpr bool Persistent(int kind) {
        return (kind >= 0 && kind <= 4) || kind == 13 || kind == 14 || Automation(kind) || kind == Shulker;
    }
    constexpr bool GeneralStorage(int kind) {
        return kind == 0 || kind == 1 || Automation(kind) || kind == Shulker || kind == EnderChest;
    }
    constexpr int Slots(int kind) {
        if (kind == 0 || kind == 1 || kind == Shulker || kind == EnderChest)
            return 27;
        if (kind == 13 || kind == Hopper)
            return 5;
        if (kind == 14)
            return 4;
        if (kind == Dropper || kind == Dispenser || kind == Crafter)
            return 9;
        if (kind >= 2 && kind <= 4)
            return 3;
        return 0;
    }
}
