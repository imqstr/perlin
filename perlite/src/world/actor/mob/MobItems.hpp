#pragma once
#include "world/inventory/Inventory.hpp"
#include "world/level/block/BlockCatalog.hpp"

#include <string>

namespace perlin::server::actor {
    // Empty when there is no such item.
    inline ItemStack stackOf(const std::string& item, int count) {
        ItemStack stack;
        if (const auto* known = BlockCatalog::Instance().ItemByName(item)) {
            stack.networkId = known->networkId;
            stack.count = static_cast<uint16_t>(count);
        }
        return stack;
    }
}
