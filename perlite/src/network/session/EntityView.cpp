#include "network/session/ClientView.hpp"

namespace perlin::server {
    void ClientView::HideItem(uint64_t id) {
        proto::RemoveEntityPacket p;
        p.entityIdSelf = static_cast<int64_t>(id);
        Send(p);
    }

    void ClientView::TakeItem(uint64_t itemId, uint64_t takerRuntimeId) {
        proto::TakeItemEntityPacket p;
        p.itemRuntimeId = itemId;
        p.takerRuntimeId = takerRuntimeId;
        Send(p);
    }

    void ClientView::CritAnimation(uint64_t id) {
        proto::AnimatePacket p;
        p.actionId = proto::AnimatePacketActionId::CriticalHit;
        p.runtimeEntityId = id;
        Send(p);
    }

    void ClientView::MobEvent(uint64_t id, int event, int data) {
        proto::EntityEventPacket p;
        p.runtimeEntityId = id;
        p.eventId = static_cast<proto::EntityEventPacketEventId>(event);
        p.data = data;
        Send(p);
    }

    void ClientView::BossBar(uint64_t entity, int type, const std::string& title, float progress) {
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

    void ClientView::ShowCredits() {
        proto::ShowCreditsPacket p;
        p.runtimeEntityId = runtimeId;
        p.status = 0;
        Send(p);
    }

    void ClientView::SendModChannel(const std::string& channel, const std::string& body) {
        proto::ScriptMessagePacket p;
        p.messageId = "perlin:" + channel;
        p.data = body;
        Send(p);
    }
}
