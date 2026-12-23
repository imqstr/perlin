#pragma once
#include "client/systems/multiplayer/GameSession.hpp"
#include "world/item/Items.hpp"

namespace perlin {
    inline bool EnablesFlight(const GameSession::ItemStackInfo& chest) {
        const auto& item = items::find(chest.name);
        return !chest.Empty() && item.glides && chest.damage < item.maxDurability - 1;
    }
}
