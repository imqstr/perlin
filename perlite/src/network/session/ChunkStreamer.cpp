#include "network/session/SessionInternal.hpp"
#include "server/ViewDistance.hpp"

#include <chrono>
#include <cmath>
#include <limits>
#include <utility>

namespace perlin::server {
    void Session::OnChunkRadius(std::span<const uint8_t> body) {
        proto::RequestChunkRadiusPacket req;
        if (!Decode(body, req) || state == State::AwaitSettings || state == State::AwaitLogin)
            return;
        const int oldRadius = radius;
        radius = GrantViewDistance(req.chunkRadius, server.config.viewDistance);
        if (radius != oldRadius)
            Log("perlite", "Chunk radius requested {}, granted {} (server maximum {})", req.chunkRadius,
                radius,
                (server.config.viewDistance == 0 ? std::string("auto")
                                                 : std::to_string(server.config.viewDistance)));
        proto::ChunkRadiusUpdatePacket reply;
        reply.chunkRadius = radius;
        Send(reply);
        PublishCenter(radius != oldRadius);
    }

    void Session::SwitchDimension(int to, double x, double y, double z) {
        StopBreaking();
        StopUsing();
        crossbowAwaitRelease = false;
        windFallProtected = false;
        fallDistance = 0;
        SetSprinting(false);
        lastMoveX = x;
        lastMoveZ = z;
        streamMotionX = streamMotionZ = 0;
        CloseWindowFromServer();
        server.windows.Close(*this);
        proto::ChangeDimensionPacket change;
        change.dimension = to;
        change.position = {static_cast<float>(x), static_cast<float>(y), static_cast<float>(z)};
        change.respawn = false;
        Send(change);
        dimension = to;
        awaitingDimensionAck = true;
        dimensionChangedAt = std::chrono::steady_clock::now();
        sent.clear();
        posX = x;
        posY = y;
        posZ = z;
        moved = true;
        // A destination's immediate chunk must outrank background render-distance requests.
        server.dimensions.World(dimension).Request(
            {static_cast<int>(std::floor(x)) >> 4, static_cast<int>(std::floor(z)) >> 4}, true);
        PublishCenter(true);
    }

    void Session::PublishCenter(bool force) {
        const ChunkPos now{static_cast<int32_t>(std::floor(posX)) >> 4,
                           static_cast<int32_t>(std::floor(posZ)) >> 4};
        if (!force && centerSent && now == center)
            return;
        center = now;
        centerSent = true;
        if (radius == 0)
            return;
        proto::NetworkChunkPublisherUpdatePacket u;
        u.coordinates = {static_cast<int32_t>(std::floor(posX)), static_cast<int32_t>(std::floor(posY)),
                         static_cast<int32_t>(std::floor(posZ))};
        u.radius = static_cast<uint32_t>(radius * 16);
        Send(u);
        const bool rounded = server.config.loopbackOnly && connection->Local();
        const bool shrinking = streamRadius > radius;
        for (auto it = sent.begin(); it != sent.end();) {
            const int64_t dx = static_cast<int64_t>(it->x) - center.x;
            const int64_t dz = static_cast<int64_t>(it->z) - center.z;
            if (shrinking ? !InStreamingViewDistance(dx, dz, radius, rounded)
                          : (dx < -radius - 1 || dx > radius + 1 || dz < -radius - 1 || dz > radius + 1))
                it = sent.erase(it);
            else
                ++it;
        }
        if (streamRadius != radius || streamOffsets.empty())
            streamOffsets = BuildChunkStreamOffsets<ChunkPos>(radius, rounded);
        streamCursor = 0;
        streamRadius = radius;
    }

    std::optional<ChunkPos> Session::ChunkFlightLead() const {
        if (!InGame() || awaitingDimensionAck || !Spectator() || FlySpeedLevel() == 1 ||
            !server.config.loopbackOnly || !connection->Local())
            return std::nullopt;
        return FlightStreamLead(center, radius, streamMotionX, streamMotionZ);
    }

    bool Session::WantsChunk(ChunkPos pos) const {
        return !sent.contains(pos) &&
               InStreamingViewDistance(static_cast<int64_t>(pos.x) - center.x,
                                       static_cast<int64_t>(pos.z) - center.z, radius,
                                       server.config.loopbackOnly && connection->Local());
    }

    proto::LevelChunkPacket Session::ChunkPacket(ChunkPos pos) const {
        proto::LevelChunkPacket chunk;
        chunk.x = pos.x;
        chunk.z = pos.z;
        chunk.dimension = dimension;
        chunk.subChunkCount = static_cast<uint32_t>(RangeOf(dimension).SectionCount());
        chunk.cacheEnabled = false;
        return chunk;
    }

    // A chunk is the same packet for every network player, so it is encoded and compressed once per
    // change of the chunk. Touches only the entry: different chunks can be sealed on different threads.
    bool Session::SealChunk(ChunkEntry& entry, ChunkPos pos) {
        const uint32_t settings = codec.SettingsKey();
        if (entry.sealedVersion == entry.column.version && entry.sealedVersion == entry.payloadVersion &&
            entry.sealedSettings == settings)
            return true;
        proto::LevelChunkPacket chunk = ChunkPacket(pos);
        chunk.payload = server.dimensions.World(dimension).Payload(entry, pos);
        std::vector<uint8_t> body;
        if (!net::EncodeChecked(chunk, body)) {
            LogWarn("perlite", "refusing to send malformed level_chunk");
            return false;
        }
        std::vector<uint8_t> content;
        BatchCodec::AppendPacket(content, proto::LevelChunkPacket::kId, body);
        entry.sealed = codec.Seal(content);
        entry.sealedVersion = entry.payloadVersion;
        entry.sealedSettings = settings;
        return true;
    }

    void Session::PrepareChunk(ChunkEntry& entry, ChunkPos pos) {
        const ServerConfig& cfg = server.config;
        if (!connection->CarriesPackets() && !cfg.debugLogPackets)
            SealChunk(entry, pos);
    }

    void Session::SendChunk(ChunkEntry& entry, ChunkPos pos) {
        const ServerConfig& cfg = server.config;
        if (connection->CarriesPackets() || cfg.debugLogPackets) {
            proto::LevelChunkPacket chunk = ChunkPacket(pos);
            server.dimensions.World(dimension).Payload(entry, pos);
            chunk.payload = std::exchange(entry.payload, {});
            entry.payloadVersion = ~0ull;
            Send(chunk);
            server.containers.SendActors(*this, pos);
            return;
        }
        if (!SealChunk(entry, pos))
            return;
        Flush();
        if (state == State::Closed)
            return;
        bool ok;
        if (cipher.Active()) {
            const std::vector<uint8_t> wire = cipher.Encrypt(entry.sealed);
            ok = connection->Send(wire.data(), wire.size(), true);
        } else {
            ok = connection->Send(entry.sealed.data(), entry.sealed.size(), true);
        }
        if (!ok)
            Close();
        else
            server.containers.SendActors(*this, pos);
    }

    void Session::StreamChunks() {
        if (radius == 0 || !centerSent)
            return;
        bool late = false;
        const bool direct = connection->CarriesPackets();
        int budget = direct                    ? std::numeric_limits<int>::max()
                     : connection->Local()     ? kChunksPerTick * 8
                     : state == State::Loading ? kChunksPerTick * 3
                                               : kChunksPerTick * 2;
        int asked = 0, sentNow = 0, examined = 0;
        auto& world = server.dimensions.World(dimension);
        const auto at = [this](const ChunkPos& offset) {
            return ChunkPos{center.x + offset.x, center.z + offset.z};
        };
        const auto outOfBudget = [&] {
            if (budget <= 0 || (direct && !connection->TakesChunks()))
                return true;
            late = sentNow > 0 && std::chrono::steady_clock::now() > server.chunkSendDeadline;
            return late;
        };
        const auto send = [&](ChunkPos pos, ChunkEntry& entry) {
            SendChunk(entry, pos);
            if (direct)
                Flush();
            if (state == State::Closed)
                return false;
            sent.insert(pos);
            budget--;
            sentNow++;
            return true;
        };
        if (const auto lead = ChunkFlightLead()) {
            const int leadX = lead->x - center.x, leadZ = lead->z - center.z;
            const int steps = std::max(std::abs(leadX), std::abs(leadZ));
            for (int step = 0; step <= steps; ++step) {
                const ChunkPos anchor{
                    center.x + static_cast<int>(std::lround(static_cast<double>(step * leadX) / steps)),
                    center.z + static_cast<int>(std::lround(static_cast<double>(step * leadZ) / steps))};
                for (int dx : {0, -1, 1})
                    for (int dz : {0, -1, 1}) {
                        const ChunkPos pos{anchor.x + dx, anchor.z + dz};
                        if (!WantsChunk(pos))
                            continue;
                        const auto entry = world.Get(pos);
                        if (entry && !outOfBudget() && !send(pos, *entry))
                            return;
                    }
            }
        }
        double sendLimit = 1e9;
        while (streamCursor < streamOffsets.size() && sent.contains(at(streamOffsets[streamCursor])))
            ++streamCursor;
        for (size_t i = streamCursor; i < streamOffsets.size(); ++i) {
            const ChunkPos offset = streamOffsets[i];
            const ChunkPos pos = at(offset);
            if (sent.contains(pos))
                continue;
            if (++examined > 256 || outOfBudget())
                break;
            const int dx = offset.x, dz = offset.z;
            const double ring = std::sqrt(static_cast<double>(dx * dx + dz * dz));
            auto entry = world.Get(pos);
            if (!entry) {
                sendLimit = std::min(sendLimit, ring + 1.5);
                if (++asked >= 192)
                    break;
                continue;
            }
            if (ring > sendLimit)
                continue;
            if (!send(pos, *entry))
                return;
        }
        if (!spawnSent && state == State::Loading) {
            size_t nearby = 0;
            for (const ChunkPos& p : sent)
                if (std::abs(p.x - center.x) <= 1 && std::abs(p.z - center.z) <= 1)
                    nearby++;
            if (nearby >= 9 || (radius < 2 && !sent.empty())) {
                proto::PlayStatusPacket spawn;
                spawn.status = proto::PlayStatusPacketStatus::PlayerSpawn;
                Send(spawn);
                spawnSent = true;
            }
        }
        // The rest goes out before the next tick.
        if (late && direct)
            server.Wake();
    }

    void Session::OnInitialized() {
        if (state != State::Loading)
            return;
        state = State::InGame;
        server.presence.Join(*this);
    }
}
