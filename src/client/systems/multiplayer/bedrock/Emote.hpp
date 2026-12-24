#pragma once

#include "client/systems/actor/Emote.hpp"
#include "protocol/Packets.hpp"

namespace perlin::bedrock {
    inline proto::EmotePacket EmotePacketFor(uint64_t runtimeId, const emotes::Clip& clip) {
        proto::EmotePacket packet;
        packet.entityId = runtimeId;
        packet.emoteId = clip.packetId;
        packet.emoteLengthTicks = clip.ticks;
        packet.flags = proto::EmotePacketFlags::MuteChat;
        return packet;
    }

    // Servers may rewrite flags and duration. Never interpret a packet as animation data.
    inline emotes::Id RemoteEmote(const proto::EmotePacket& packet, uint64_t self) {
        if (!self || !packet.entityId || packet.entityId == self)
            return emotes::Id::None;
        const auto* clip = emotes::FindPacket(packet.emoteId);
        return clip ? clip->id : emotes::Id::None;
    }
}
