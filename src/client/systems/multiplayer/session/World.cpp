#include "client/systems/multiplayer/GameSession.hpp"
#include "world/level/block/BlockPalette.hpp"

#include <utility>
#include <vector>

namespace perlin {
    void GameSession::TickLids() {
        const auto& rules = Rules().shulkerLid;
        std::vector<physics::ShulkerLid> open;
        for (const auto& [cell, facing] : BlockEntities().OpenLids()) {
            const auto [x, y, z] = cell;
            bool loaded = false;
            const uint16_t block = NetLevel().GetBlock(x, y, z, loaded);
            if (loaded && block == 0) {
                BlockEntities().ForgetLid(cell);
                continue;
            }
            const bool shulkerBox = IsShulkerBox(Palette().Registry().Name(block));
            const auto lid = BlockEntities().TickLid(cell, shulkerBox ? rules.step : physics::kChestLidStep);
            if (shulkerBox && !lid.closed())
                open.push_back(
                    physics::OpenShulkerLid(cell, Palette().ShulkerBoxFace(block, facing), lid, rules));
        }
        NetLevel().SetShulkerLids(std::move(open));
    }
}
