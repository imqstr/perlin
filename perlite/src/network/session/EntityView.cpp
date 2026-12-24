#include "network/session/SessionInternal.hpp"

namespace perlin::server {
    void Session::HideItem(uint64_t id) {
        proto::RemoveEntityPacket p;
        p.entityIdSelf = static_cast<int64_t>(id);
        Send(p);
    }

    void Session::TakeItem(uint64_t itemId, uint64_t takerRuntimeId) {
        proto::TakeItemEntityPacket p;
        p.itemRuntimeId = itemId;
        p.takerRuntimeId = takerRuntimeId;
        Send(p);
    }

    void Session::CritAnimation(uint64_t id) {
        proto::AnimatePacket p;
        p.actionId = proto::AnimatePacketActionId::CriticalHit;
        p.runtimeEntityId = id;
        Send(p);
    }

    void Session::MobEvent(uint64_t id, int event, int data) {
        proto::EntityEventPacket p;
        p.runtimeEntityId = id;
        p.eventId = static_cast<proto::EntityEventPacketEventId>(event);
        p.data = data;
        Send(p);
    }

    void Session::BossBar(uint64_t entity, int type, const std::string& title, float progress) {
        proto::BossEventPacket p;
        p.targetEntityId = static_cast<int64_t>(entity);
        p.type = static_cast<proto::BossEventPacketType>(type);
        p.title = title;
        p.filteredTitle = title;
        p.progress = progress;
        p.color = proto::BossEventPacketColor::Purple;
        p.overlay = proto::BossEventPacketOverlay::Progress;
        Send(p);
    }

    void Session::ShowCredits() {
        proto::ShowCreditsPacket p;
        p.runtimeEntityId = runtimeId;
        p.status = 0;
        Send(p);
    }

    void Session::SendModChannel(const std::string& channel, const std::string& body) {
        proto::ScriptMessagePacket p;
        p.messageId = "perlin:" + channel;
        p.data = body;
        Send(p);
    }
}
