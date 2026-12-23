#include "client/systems/multiplayer/bedrock/GameSession.hpp"
#include "util/Log.hpp"

#include <algorithm>
#include <mutex>

namespace perlin {
    using namespace proto;

    namespace {
        constexpr size_t kReplayUndoBytes = static_cast<size_t>(768) << 20;

        void AppendBlockAction(std::vector<session::ReplayClientEvent>& events, const auto& action) {
            session::ReplayClientEvent event;
            event.kind = session::ReplayClientEvent::Kind::BlockAction;
            event.action = static_cast<uint32_t>(action.action);
            event.x = action.position.x;
            event.y = action.position.y;
            event.z = action.position.z;
            event.face = action.face;
            events.push_back(event);
        }
    }

    void bedrock::GameSession::BeginReplayMode(const std::string& name, uint64_t localRuntimeId,
                                               int protocol) {
        cameraEffects.Reset();
        Player().Reset();
        Movement().ResetSeat();
        ResetSessionItems();
        observers.replayMode = true;
        Connection().playerName = name;
        Movement().runtimeId = localRuntimeId;
        Connection().codec.store({protocol, -1});
        net::context::SetProtocol(protocol);
        Connection().stage = perlin::session::ConnectionStage::InGame;
        netLevel.EnableUndo(kReplayUndoBytes);
    }

    std::future<void> bedrock::GameSession::StartRecordingBlobs(std::shared_ptr<BlobCache> store) {
        std::lock_guard lock(observers.blobMutex);
        observers.recordedBlobs = store;
        std::vector<uint64_t> earlier(observers.usedBlobs.begin(), observers.usedBlobs.end());
        return std::async(std::launch::async, [store = std::move(store), earlier = std::move(earlier)] {
            BlobCache::Instance().CopyTo(*store, earlier);
        });
    }

    void bedrock::GameSession::StopRecordingBlobs() {
        std::lock_guard lock(observers.blobMutex);
        observers.recordedBlobs.reset();
    }

    void bedrock::GameSession::SetReplayBlobs(std::shared_ptr<BlobCache> store) {
        observers.replayBlobs = std::move(store);
    }

    void bedrock::GameSession::InjectClientPacket(uint32_t id, const std::vector<uint8_t>& body) {
        if (!observers.replayMode)
            return;
        const net::context::ScopedSettings codecScope(PacketCodecSettings());
        if (!observers.replayClientReady) {
            observers.replayClientReady = true;
            observers.replayClientDispatcher.On<AnimatePacket>([this](const AnimatePacket& packet) {
                if (packet.actionId != AnimatePacketActionId::SwingArm)
                    return;
                ReplayClientEvent event;
                event.kind = ReplayClientEvent::Kind::Swing;
                event.offhand = packet.hand == 1;
                observers.replayClientEvents.push_back(event);
            });
            observers.replayClientDispatcher.On<MobEquipmentPacket>([this](const MobEquipmentPacket& packet) {
                ReplayClientEvent event;
                event.kind = ReplayClientEvent::Kind::Hotbar;
                event.slot = packet.selectedSlot;
                observers.replayClientEvents.push_back(event);
            });
            observers.replayClientDispatcher.On<PlayerActionPacket>([this](const PlayerActionPacket& packet) {
                AppendBlockAction(observers.replayClientEvents, packet);
            });
            observers.replayClientDispatcher.On<PlayerAuthInputPacket>([this](const auto& packet) {
                const auto appendActions = [&](const auto& list) {
                    for (const auto& action : list)
                        AppendBlockAction(observers.replayClientEvents, action);
                };
                if constexpr (requires { packet.blockAction.has_value(); }) {
                    if (packet.blockAction.has_value())
                        appendActions(*packet.blockAction);
                } else {
                    appendActions(packet.blockAction);
                }
            });
        }
        observers.replayClientDispatcher.Dispatch(id, body.data(), body.size());
    }

    bool bedrock::GameSession::SendRaw(uint32_t id, const std::vector<uint8_t>& body) {
        const net::context::ScopedSettings codecScope(PacketCodecSettings());
        return bedrockSession.Transmit(id, body, true);
    }

    void bedrock::GameSession::HandleInjected(uint32_t id, const std::vector<uint8_t>& body) {
        bedrockSession.DispatchPacket(id, body, true);
    }
}
