#include "client/systems/multiplayer/session/NetworkStats.hpp"

namespace perlin::session {

    uint64_t NetworkStats::ReceivedBedrockPacket(uint32_t id, size_t size) {
        const auto now = std::chrono::steady_clock::now().time_since_epoch();
        ++received.packets;
        received.bytes += size;
        received.lastId = id;
        received.lastPacketMs = std::chrono::duration_cast<std::chrono::milliseconds>(now).count();
        return ++idCounts[id];
    }

    void NetworkStats::SetJavaTotals(uint64_t bytes, uint64_t packets) {
        received.bytes = bytes;
        received.packets = packets;
    }

    const NetworkStats::Received& NetworkStats::ReceiveTotals() const {
        return received;
    }

    const std::map<uint32_t, uint64_t>& NetworkStats::PacketCounts() const {
        return idCounts;
    }

}
