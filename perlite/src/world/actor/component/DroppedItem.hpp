#pragma once
#include "world/inventory/Inventory.hpp"

namespace perlin::server::actor {
    struct DroppedItem {
        ItemStack stack;
        int pickupDelay = 10;
        bool fromFishing = false;
    };
}
