#include "client/systems/multiplayer/GameSession.hpp"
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

    void GameSession::BeginReplayMode(const std::string& name, uint64_t localRuntimeId, int protocol) {
        cameraEffects.Reset();
        ResetLocalPlayer();
        {
            std::lock_guard lock(statusMutex);
            ResetSessionItemsLocked();
        }
        observers.replayMode = true;
        playerName = name;
        motionState.runtimeId = localRuntimeId;
        {
            std::lock_guard codecLock(connectionState.codecMutex);
            connectionState.serverProtocol = protocol;
            connectionState.shieldItemId = -1;
        }
        net::context::SetProtocol(protocol);
        state = State::InGame;
        netLevel.EnableUndo(kReplayUndoBytes);
    }

    bool GameSession::BeginJavaReplay(const std::string& name, const std::string& uuid,
                                      uint64_t localRuntimeId, java::Version version) {
        SelectJavaVersion(version);
        if (!javaSession)
            return false;
        observers.replayMode = true;
        playerName = name;
        motionState.runtimeId = localRuntimeId;
        javaPlay.OpenReplay(name, uuid);
        state = State::InGame;
        netLevel.EnableUndo(kReplayUndoBytes);
        return true;
    }

    std::future<void> GameSession::StartRecordingBlobs(std::shared_ptr<BlobCache> store) {
        std::lock_guard lock(observers.blobMutex);
        observers.recordedBlobs = store;
        std::vector<uint64_t> earlier(observers.usedBlobs.begin(), observers.usedBlobs.end());
        return std::async(std::launch::async, [store = std::move(store), earlier = std::move(earlier)] {
            BlobCache::Instance().CopyTo(*store, earlier);
        });
    }

    void GameSession::StopRecordingBlobs() {
        std::lock_guard lock(observers.blobMutex);
        observers.recordedBlobs.reset();
    }

    void GameSession::SetReplayBlobs(std::shared_ptr<BlobCache> store) {
        observers.replayBlobs = std::move(store);
    }

    void GameSession::ReplayRetainWorld(bool retain) {
        observers.worldRetained = retain;
    }

    bool GameSession::IsReplay() const {
        return observers.replayMode;
    }

    void GameSession::ReplaySelectSlot(int slot) {
        std::lock_guard lock(statusMutex);
        inventory.selected = std::clamp(slot, 0, inventory::kHotbarCount - 1);
    }

    void GameSession::TakeReplayClientEvents(std::vector<ReplayClientEvent>& out) {
        out.insert(out.end(), observers.replayClientEvents.begin(), observers.replayClientEvents.end());
        observers.replayClientEvents.clear();
    }

    void GameSession::InjectJavaClientPacket(uint32_t id, const std::vector<uint8_t>& body) {
        java::Reader in{body};
        ReplayClientEvent event;
        switch (id) {
        case 0x07: { // digging: start, abort and finish have the same numbers in both editions
            event.kind = ReplayClientEvent::Kind::BlockAction;
            event.action = in.U8();
            in.Position(event.x, event.y, event.z);
            event.face = in.U8();
            if (event.action > 2)
                return;
            break;
        }
        case 0x09:
            event.kind = ReplayClientEvent::Kind::Hotbar;
            event.slot = in.U16();
            break;
        case 0x0a:
            event.kind = ReplayClientEvent::Kind::Swing;
            event.offhand = in.Remaining() && in.U8() == 1;
            break;
        default:
            return;
        }
        if (in.ok)
            observers.replayClientEvents.push_back(event);
    }

    void GameSession::InjectClientPacket(uint32_t id, const std::vector<uint8_t>& body) {
        if (!observers.replayMode)
            return;
        if (javaSession) {
            InjectJavaClientPacket(id, body);
            return;
        }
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

    void GameSession::SetPacketHandler(PacketHandler handler) {
        observers.onPacket = std::move(handler);
    }

    void GameSession::SetDroppedPackets(std::vector<uint32_t> ids) {
        std::lock_guard<std::mutex> lk(observers.dropMutex);
        observers.dropped.assign(ids.begin(), ids.end());
        observers.dropActive.store(!observers.dropped.empty(), std::memory_order_release);
    }

    std::vector<std::pair<uint32_t, uint32_t>> GameSession::PacketCounts() {
        const auto counts = networkStats.PacketCounts();
        std::vector<std::pair<uint32_t, uint32_t>> out;
        out.reserve(counts.size());
        for (const auto& [id, count] : counts)
            out.emplace_back(id, static_cast<uint32_t>(count));
        return out;
    }

    bool GameSession::SendRaw(uint32_t id, const std::vector<uint8_t>& body) {
        const net::context::ScopedSettings codecScope(PacketCodecSettings());
        return bedrockSession.Transmit(id, body, true);
    }

    void GameSession::SetDroppedOutgoing(std::vector<uint32_t> ids) {
        std::lock_guard<std::mutex> lk(observers.dropMutex);
        observers.droppedOut.assign(ids.begin(), ids.end());
        observers.dropOutActive.store(!observers.droppedOut.empty(), std::memory_order_release);
    }

    void GameSession::SetRecordTap(RecordTap tap) {
        std::lock_guard<std::mutex> lk(observers.tapMutex);
        observers.recordTap = std::move(tap);
        observers.tapActive.store(static_cast<bool>(observers.recordTap), std::memory_order_release);
    }

    void GameSession::SetSentTap(SentTap tap) {
        std::lock_guard<std::mutex> lk(observers.tapMutex);
        observers.sentTap = std::move(tap);
        observers.sentTapActive.store(static_cast<bool>(observers.sentTap), std::memory_order_release);
    }
}
