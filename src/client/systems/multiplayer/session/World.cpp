#include "client/systems/multiplayer/GameSession.hpp"
#include "world/level/block/BlockPalette.hpp"
#include <utility>

namespace perlin {
    void GameSession::AdoptWorld(GameSession& source) {
        netLevel.TakeFrom(source.netLevel);
        blockEntities.TakeFrom(source.blockEntities);
    }

    void GameSession::ReplayEpoch(int64_t epoch) {
        netLevel.SetEpoch(epoch);
    }

    bool GameSession::ReplayRewindWorld(int64_t epoch) {
        return netLevel.RewindTo(epoch);
    }

    bool GameSession::ReplayCanRewind(int64_t epoch) const {
        return netLevel.CanRewindTo(epoch);
    }

    CameraEffects& GameSession::Camera() {
        return cameraEffects;
    }

    Level& GameSession::NetLevel() {
        return netLevel;
    }

    BlockEntityStore& GameSession::BlockEntities() {
        return blockEntities;
    }

    const BlockEntityStore& GameSession::BlockEntities() const {
        return blockEntities;
    }

    void GameSession::TickLids() {
        const auto& rules = Rules().shulkerLid;
        std::vector<physics::ShulkerLid> open;
        for (const auto& [cell, facing] : blockEntities.OpenLids()) {
            const auto [x, y, z] = cell;
            bool loaded = false;
            const uint16_t block = netLevel.GetBlock(x, y, z, loaded);
            if (loaded && block == 0) {
                blockEntities.ForgetLid(cell);
                continue;
            }
            const bool shulkerBox = IsShulkerBox(blockPalette.Name(block));
            const auto lid = blockEntities.TickLid(cell, shulkerBox ? rules.step : physics::kChestLidStep);
            if (shulkerBox && !lid.closed())
                open.push_back(
                    physics::OpenShulkerLid(cell, blockPalette.ShulkerBoxFace(block, facing), lid, rules));
        }
        netLevel.SetShulkerLids(std::move(open));
    }

    entity::EntityTracker& GameSession::Entities() {
        return entities;
    }

}
