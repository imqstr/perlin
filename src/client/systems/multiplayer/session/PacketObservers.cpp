#include "client/systems/multiplayer/session/PacketObservers.hpp"

#include <utility>

namespace perlin::session {
    void PacketObservers::SetDroppedPackets(std::vector<uint32_t> ids) {
        std::lock_guard<std::mutex> lk(dropMutex);
        dropped.assign(ids.begin(), ids.end());
        dropActive.store(!dropped.empty(), std::memory_order_release);
    }

    void PacketObservers::SetDroppedOutgoing(std::vector<uint32_t> ids) {
        std::lock_guard<std::mutex> lk(dropMutex);
        droppedOut.assign(ids.begin(), ids.end());
        dropOutActive.store(!droppedOut.empty(), std::memory_order_release);
    }

    void PacketObservers::SetRecordTap(RecordTap tap) {
        std::lock_guard<std::mutex> lk(tapMutex);
        recordTap = std::move(tap);
        tapActive.store(static_cast<bool>(recordTap), std::memory_order_release);
    }

    void PacketObservers::SetSentTap(SentTap tap) {
        std::lock_guard<std::mutex> lk(tapMutex);
        sentTap = std::move(tap);
        sentTapActive.store(static_cast<bool>(sentTap), std::memory_order_release);
    }

    void PacketObservers::TakeReplayClientEvents(std::vector<ReplayClientEvent>& out) {
        out.insert(out.end(), replayClientEvents.begin(), replayClientEvents.end());
        replayClientEvents.clear();
    }
}
