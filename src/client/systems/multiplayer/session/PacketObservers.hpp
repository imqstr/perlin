#pragma once
#include "client/systems/replay/PacketRecording.hpp"
#include "client/systems/multiplayer/BlobCache.hpp"
#include "client/systems/multiplayer/session/Views.hpp"
#include "network/bedrock/PacketDispatcher.hpp"
#include <atomic>
#include <functional>
#include <memory>
#include <mutex>
#include <unordered_set>
#include <vector>

namespace perlin::session {
    struct PacketObservers {
        using SentTap = std::function<void(uint32_t id, const std::vector<uint8_t>& body)>;
        using RecordTap = recording::Tap;
        using PacketHandler = std::function<void(uint32_t id, const std::vector<uint8_t>& body)>;

        void SetDroppedPackets(std::vector<uint32_t> ids);
        void SetDroppedOutgoing(std::vector<uint32_t> ids);
        void SetRecordTap(RecordTap tap);
        void SetSentTap(SentTap tap);
        void TakeReplayClientEvents(std::vector<ReplayClientEvent>& out);

        PacketHandler onPacket;
        RecordTap recordTap;
        SentTap sentTap;
        std::atomic<bool> sentTapActive{false};
        std::mutex tapMutex;
        std::atomic<bool> tapActive{false};
        // Servers with a client cache send the hashes of terrain the player already has. A recording
        // stores the blobs behind them, and a replay reads them from there.
        std::mutex blobMutex;
        std::unordered_set<uint64_t> usedBlobs;
        std::shared_ptr<BlobCache> recordedBlobs;
        std::shared_ptr<BlobCache> replayBlobs; // set before the replay starts
        bool replayMode = false;
        // While set, a change of dimension leaves the blocks alone: the world was kept from later on in
        // the replay, and these packets only catch the rest of the session up with it.
        bool worldRetained = false;
        net::PacketDispatcher replayClientDispatcher;
        bool replayClientReady = false;
        std::vector<ReplayClientEvent> replayClientEvents;
        std::mutex dropMutex;
        std::vector<uint32_t> dropped;
        std::atomic<bool> dropActive{false};
        std::vector<uint32_t> droppedOut;
        std::atomic<bool> dropOutActive{false};
    };
}
