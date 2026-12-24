#pragma once
#include "world/inventory/Inventory.hpp"

namespace perlin::server::player {
    // What the player struck with last. The loot of a kill depends on it.
    struct LastWeapon {
        ItemStack item;
    };
}
