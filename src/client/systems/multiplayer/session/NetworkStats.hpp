#pragma once

#include "network/LatencySamples.hpp"

#include <atomic>
#include <chrono>
#include <cstddef>
#include <cstdint>
#include <map>
#include <string>

namespace perlin::session {
    struct NetworkStats {
        struct Received {
            uint64_t packets = 0;
            uint64_t bytes = 0;
            uint32_t lastId = 0;
            int64_t lastPacketMs = 0;
        };

        // Returns how many packets with this ID have arrived.
        uint64_t ReceivedBedrockPacket(uint32_t id, size_t size);
        void SetJavaTotals(uint64_t bytes, uint64_t packets);
        const Received& ReceiveTotals() const;
        const std::map<uint32_t, uint64_t>& PacketCounts() const;

        // Only HandleBatch and its caller UpdateBedrock touch the sub-client count.
        uint64_t otherSubClientPackets = 0;
        std::string lastViolation;
        uint64_t latencyRequests = 0, latencyReplies = 0, latencyReplyFailures = 0;
        uint64_t rxWireBytes = 0;
        std::chrono::steady_clock::time_point diagAt;
        uint64_t diagPrevPackets = 0;
        uint64_t diagPrevOtherSubClientPackets = 0;
        bool diagLostLogged = false;

        LatencySamples receiveLatency, codecLatency, dispatchLatency;

        // The chunk worker sends requests and reads the ping. transmitLatency is guarded by txMutex.
        std::atomic<uint64_t> txPackets{0}, txBytes{0};
        LatencySamples transmitLatency;
        std::atomic<float> transportPingMs{-1.0f};
        std::chrono::steady_clock::time_point nextTransportSample{};

    private:
        Received received;
        std::map<uint32_t, uint64_t> idCounts;
    };
}
