#include "client/systems/multiplayer/GameSession.hpp"
#include "util/Log.hpp"
#include <algorithm>
#include <mutex>

namespace perlin {
    using namespace proto;
    void GameSession::ReplayRetainWorld(bool retain) {
        observers.worldRetained = retain;
    }

    bool GameSession::IsReplay() const {
        return observers.replayMode;
    }

    void GameSession::ReplaySelectSlot(int slot) {
        inventory.selected = std::clamp(slot, 0, inventory::kHotbarCount - 1);
    }

    void GameSession::TakeReplayClientEvents(std::vector<ReplayClientEvent>& out) {
        out.insert(out.end(), observers.replayClientEvents.begin(), observers.replayClientEvents.end());
        observers.replayClientEvents.clear();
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
