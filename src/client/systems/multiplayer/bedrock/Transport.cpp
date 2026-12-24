#include "client/systems/multiplayer/bedrock/ReplayPackets.hpp"
#include "client/systems/diagnostics/FrameProfiler.hpp"
#include "client/systems/multiplayer/bedrock/GameSession.hpp"
#include "network/bedrock/PacketHeader.hpp"
#include "client/systems/multiplayer/PacketLog.hpp"
#include "util/Log.hpp"

#include <algorithm>
#include <chrono>
#include <mutex>
#include <utility>

namespace perlin {
    namespace {
        // The blocks that a tick of movement and its replays can reach.
        constexpr float kReach = 16.0f;

        bool BesidePlayer(const session::PlayerPose& pose, int32_t x, int32_t z, int32_t size) {
            const auto close = [&](float at, int32_t from) {
                return at > static_cast<float>(from) - kReach &&
                       at < static_cast<float>(from + size) + kReach;
            };
            return close(pose.x, x) && close(pose.z, z);
        }

        bool ChangesBlocksBeside(const session::PlayerPose& pose, uint32_t id,
                                 const std::vector<uint8_t>& body) {
            net::ReadStream stream(body.data(), body.size());
            if (id == proto::UpdateSubchunkBlocksPacket::kId) {
                proto::UpdateSubchunkBlocksPacket changes;
                return proto::Read(stream, changes) && BesidePlayer(pose, changes.x, changes.z, 16);
            }
            if (id == proto::UpdateBlockPacket::kId) {
                proto::UpdateBlockPacket change;
                return proto::Read(stream, change) &&
                       BesidePlayer(pose, change.position.x, change.position.z, 1);
            }
            if (id == proto::UpdateBlockSyncedPacket::kId) {
                proto::UpdateBlockSyncedPacket change;
                return proto::Read(stream, change) &&
                       BesidePlayer(pose, change.position.x, change.position.z, 1);
            }
            return false;
        }
    }

    bool bedrock::Session::Transmit(uint32_t packetId, const std::vector<uint8_t>& body) {
        auto& observers = game.Observers();
        auto& stats = game.Stats();

        if (packetId > wire::PacketHeader::kIdMask)
            return false;
        // Every caller binds the settings for these bytes. Keep that snapshot
        // through taps and logging even if a reconnect changes the session.
        if (observers.sentTapActive.load(std::memory_order_acquire)) {
            std::lock_guard<std::mutex> tl(observers.tapMutex);
            if (observers.sentTap)
                observers.sentTap(packetId, body);
        }
        if (observers.replayMode)
            return true;
        packetlog::Record(true, packetId, body.data(), body.size());
        if (IsReplayClientPacket(packetId) && observers.tapActive.load(std::memory_order_acquire)) {
            std::lock_guard<std::mutex> tl(observers.tapMutex);
            if (observers.recordTap)
                observers.recordTap(recording::Outgoing, packetId, body);
        }
        if (observers.dropOutActive.load(std::memory_order_acquire)) {
            std::lock_guard<std::mutex> lk(observers.dropMutex);
            if (std::ranges::find(observers.droppedOut, packetId) != observers.droppedOut.end())
                return true;
        }
        std::lock_guard<std::mutex> txLock(txMutex);
        if (!QueueLocked(packetId, body))
            return false;
        stats.txPackets++;
        stats.txBytes += body.size();
        return true;
    }

    void bedrock::Session::Flush() {
        std::lock_guard lock(txMutex);
        if (outgoing.empty())
            return;
        const auto started = NetworkClock::now();
        std::vector<uint8_t> batch = batchCodec.Seal(outgoing);
        outgoing.clear();
        if (cipher && cipher->Active() && !cipher->EncryptInPlace(batch)) {
            game.Connection().stage = session::ConnectionStage::Failed;
            return;
        }
        net->SendReliable(batch);
        game.Stats().transmitLatency.Add(
            std::chrono::duration<double, std::milli>(NetworkClock::now() - started).count());
    }

    void bedrock::Session::StartBatchPipeline() {
        if (!game.Observers().replayMode && StartReceive())
            Log("net", "ordered asynchronous receive codec enabled");
        else
            batchPipelineAttempted = true;
    }

    void bedrock::Session::StopBatchPipeline() {
        StopReceive();
        game.Stats().transportPingMs = -1.0f;
    }

    namespace {
        struct DispatchTimer {
            LatencySamples& samples;
            NetworkClock::time_point start;
            ~DispatchTimer() {
                samples.Add(std::chrono::duration<double, std::milli>(NetworkClock::now() - start).count());
            }
        };
    }

    bool bedrock::Session::HandleNext() {
        if (net && net->CarriesPackets()) {
            Packet packet;
            if (!net->TryReceivePacket(packet))
                return false;
            HandlePacket(std::move(packet));
            return true;
        }
        PreparedBatch batch;
        if (!Receive(batch))
            return false;
        HandleBatch(std::move(batch));
        return true;
    }

    void bedrock::Session::HandlePacket(Packet packet) {
        auto& stats = game.Stats();
        const auto started = NetworkClock::now();
        stats.receiveLatency.Add(
            std::chrono::duration<double, std::milli>(started - packet.received).count());
        const DispatchTimer timer{stats.dispatchLatency, started};
        stats.rxWireBytes += packet.body.size();
        DispatchPacket(packet.id, std::move(packet.body));
    }

    void bedrock::Session::HandleBatch(PreparedBatch batch) {
        auto& stats = game.Stats();

        if (game.Connection().Cancelled())
            return;
        const auto dispatchStarted = NetworkClock::now();
        if (batch.received != NetworkClock::time_point{})
            stats.receiveLatency.Add(
                std::chrono::duration<double, std::milli>(dispatchStarted - batch.received).count());
        if (batch.decoding != NetworkClock::time_point{} && batch.ready >= batch.decoding)
            stats.codecLatency.Add(
                std::chrono::duration<double, std::milli>(batch.ready - batch.decoding).count());
        const DispatchTimer timer{stats.dispatchLatency, dispatchStarted};
        if (!batch.error.empty()) {
            game.Connection().Fail(std::move(batch.error));
            return;
        }
        stats.rxWireBytes += batch.wireBytes;
        if (batch.bytes.size() == batch.offset)
            return;
        wire::Reader r(batch.bytes.data() + batch.offset, batch.bytes.size() - batch.offset);
        for (;;) {
            wire::FramedPacket packet;
            const auto result = wire::ReadFramedPacket(r, packet);
            if (result == wire::PacketReadResult::End)
                return;
            if (result != wire::PacketReadResult::Packet) {
                game.Connection().Fail(result == wire::PacketReadResult::TruncatedBatch
                                           ? "truncated batch"
                                           : "truncated packet header");
                return;
            }
            if (!packet.header.ForPrimaryClient()) {
                ++stats.otherSubClientPackets;
                continue;
            }
            if (game.Connection().Cancelled())
                return;
            DispatchPacket(packet.header.id, {packet.body.begin(), packet.body.end()});
            if (game.Connection().Cancelled() || game.Connection().Failed())
                return;
        }
    }

    void bedrock::Session::DispatchPacket(uint32_t id, std::vector<uint8_t> body, bool injected) {
        if (game.Connection().Cancelled())
            return;
        const net::context::Settings codec = game.PacketCodecSettings();
        const net::context::ScopedSettings codecScope(codec);
        const uint64_t seen = game.Stats().ReceivedBedrockPacket(id, body.size());
        if (game.Observers().onPacket)
            game.Observers().onPacket(id, body);
        if (game.Observers().tapActive.load(std::memory_order_acquire)) {
            std::lock_guard<std::mutex> tl(game.Observers().tapMutex);
            if (game.Observers().recordTap)
                game.Observers().recordTap(injected ? recording::Injected : recording::Incoming, id, body);
        }
        if (game.Observers().dropActive.load(std::memory_order_acquire)) {
            std::lock_guard<std::mutex> lk(game.Observers().dropMutex);
            if (std::ranges::find(game.Observers().dropped, id) != game.Observers().dropped.end())
                return;
        }
        if (!injected && game.Stats().ReceiveTotals().packets <= 12) {
            static const char* hx = "0123456789abcdef";
            std::string h;
            for (size_t i = 0; i < body.size() && i < 64; i++) {
                h += hx[body[i] >> 4];
                h += hx[body[i] & 15];
            }
            Log("net", "packet #{} id {} len {} hex {}", game.Stats().ReceiveTotals().packets, id,
                body.size(), h);
        }
        if (!injected && seen == 1)
            Log("net", "first {} (id {}, {} bytes) after {} ms", proto::PacketName(id), id, body.size(),
                std::chrono::duration_cast<std::chrono::milliseconds>(NetworkClock::now() - joinStarted)
                    .count());

        if (!injected && !firstTerrainReceived &&
            (id == proto::LevelChunkPacket::kId || id == proto::SubchunkPacket::kId)) {
            firstTerrainReceived = true;
            TraceJoin("first terrain packet");
        }
        packetlog::Record(false, id, body.data(), body.size());
        const frame::NoteScope note(proto::PacketName(id));
        if (id == proto::LevelChunkPacket::kId || id == proto::SubchunkPacket::kId ||
            id == proto::ClientCacheMissResponsePacket::kId || id == proto::UpdateBlockPacket::kId ||
            id == proto::UpdateBlockSyncedPacket::kId || id == proto::UpdateSubchunkBlocksPacket::kId ||
            id == proto::BlockEntityDataPacket::kId) {
            const bool besidePlayer = ChangesBlocksBeside(game.Movement().Pose(), id, body);
            game.chunkPipeline.Enqueue(game.NetLevel(), id, std::move(body), codec, besidePlayer);
            return;
        }
        bool worldRead = id == proto::ContainerOpenPacket::kId || id == proto::OpenSignPacket::kId;
        if (id == proto::LevelEventPacket::kId) {
            proto::LevelEventPacket event;
            net::ReadStream stream(body.data(), body.size());
            if (proto::Read(stream, event))
                worldRead = event.event == proto::LevelEventPacketEvent::BlockStartBreak ||
                            event.event == proto::LevelEventPacketEvent::BlockBreakSpeed ||
                            event.event == proto::LevelEventPacketEvent::BlockStopBreak;
        }
        if (worldRead) {
            const uint64_t generation = game.chunkPipeline.ReceivedGeneration(game.NetLevel());
            const auto barrier = game.chunkPipeline.WaitForEarlierWork(game.NetLevel(), generation);
            if (barrier == bedrock::ChunkPipeline::BarrierResult::Cancelled)
                return;
            if (barrier == bedrock::ChunkPipeline::BarrierResult::Reentrant) {
                Log("chunk", "cancelled reentrant world-reading packet {} from the chunk worker",
                    proto::PacketName(id));
                return;
            }
            std::lock_guard commitLock(game.chunkPipeline.commitMutex);
            if (generation != game.NetLevel().IngestGeneration())
                return;
            game.dispatcher.Dispatch(id, body.data(), body.size());
            return;
        }
        game.dispatcher.Dispatch(id, body.data(), body.size());
    }

    bool bedrock::Session::SendLatencyReply(uint64_t timestamp) {
        proto::NetworkStackLatencyPacket p;
        // The native reader converts milliseconds to nanoseconds in an unsigned
        // 64-bit value. The reply writes that value and keeps the server flag.
        p.timestamp = timestamp * uint64_t{1'000'000};
        p.needsResponse = 1;
        ++game.Stats().latencyRequests;
        if (game.Send(p)) {
            ++game.Stats().latencyReplies;
            return true;
        }
        ++game.Stats().latencyReplyFailures;
        return false;
    }
}
