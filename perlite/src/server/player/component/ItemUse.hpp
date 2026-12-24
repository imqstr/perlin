#pragma once
#include "world/inventory/Inventory.hpp"

namespace perlin::server::player {
    // Eating, drinking or drawing. It ends when the hand holds something else.
    struct ItemUse {
        int ticks = 0;
        int slot = 0;
        int16_t item = 0;
        int32_t stackId = 0;
        uint16_t meta = 0;
        bool offhand = false;

        ItemUse() = default;
        ItemUse(const ItemStack& held, int slot, bool offhand)
            : slot(slot), item(held.networkId), stackId(held.stackId), meta(held.meta), offhand(offhand) {}
        bool Holds(const ItemStack& held, int selected) const {
            return selected == slot && !held.Empty() && held.networkId == item && held.stackId == stackId &&
                   held.meta == meta;
        }
    };
}
