#pragma once

#include "protocol/Packets.hpp"

#include <cstdint>

namespace perlin::bedrock {
    constexpr bool IsReplayClientPacket(uint32_t id) {
        return id == proto::PlayerAuthInputPacket::kId || id == proto::PlayerActionPacket::kId ||
               id == proto::AnimatePacket::kId || id == proto::MobEquipmentPacket::kId;
    }

    // Only skip changes covered by the retained world's undo history.
    constexpr bool IsReplayWorldPacket(uint32_t id) {
        return id == proto::UpdateBlockPacket::kId || id == proto::LevelChunkPacket::kId ||
               id == proto::UpdateBlockSyncedPacket::kId || id == proto::UpdateSubchunkBlocksPacket::kId ||
               id == proto::SubchunkPacket::kId;
    }
}
