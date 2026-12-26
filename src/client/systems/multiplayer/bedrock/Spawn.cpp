#include "client/systems/multiplayer/bedrock/GameSession.hpp"
#include "client/systems/multiplayer/SessionPolicy.hpp"
#include "util/Log.hpp"

#include <algorithm>
#include <chrono>
#include <cmath>
#include <utility>

namespace perlin {
    void bedrock::Session::FinishLoadingIfReady() {
        const auto now = std::chrono::steady_clock::now();
        const auto current = game.Movement().Pose();
        const bool initialRemoteSpawn = game.Loading().spawnSeen && !game.Loading().repeatSpawn &&
                                        !game.World().dimAckPending && net && !net->IsLocalLoopback();
        const bool allowPublisher = initialRemoteSpawn && !game.Loading().spawnPoseConfirmed &&
                                    now - game.Loading().spawnAt >= std::chrono::seconds(1);
        const auto ready = session::SelectSpawnTerrain(
            current.x, current.z, current.known, allowPublisher, game.Loading().viewCenterChunk[0],
            game.Loading().viewCenterChunk[1], game.Loading().viewRadiusChunks, [&](int cx, int cz) {
                return game.ColumnSettled(cx, cz) && game.NetLevel().ColumnReady(cx, cz);
            });
        const bool waitingForTerrain = ready == session::SpawnTerrain::Wait;
        // Some proxies send PlayerSpawn and wait for its ACK before sending any terrain.
        if (waitingForTerrain &&
            !session::CanAcknowledgeSpawnBeforeTerrain(initialRemoteSpawn, current.known))
            return;
        // Some older proxies omit PlayerSpawn; tolerate that only after terrain actually exists.
        if (!game.Loading().spawnSeen && now - game.Loading().startGameAt <= std::chrono::seconds(8))
            return;
        const bool publisher = ready == session::SpawnTerrain::Publisher;
        // The ACK carries only the runtime ID. A publisher fallback also needs
        // authoritative placement before the collision footprint can be checked.
        game.Loading().spawnPlacementNeedsPose = publisher;
        game.Loading().spawnPlacementPending = publisher || waitingForTerrain;
        // Only the first PlayerSpawn after a StartGame is answered.
        if (std::exchange(game.Loading().repeatSpawn, false)) {
            game.Loading().initializedSent = true;
        } else if (AcknowledgeSpawn()) {
            SendLoadingScreen(false);
            if (publisher)
                Log("bedrock",
                    "initialization ACK at streamed publisher column ({},{}); waiting for authoritative player placement",
                    game.Loading().viewCenterChunk[0].load(), game.Loading().viewCenterChunk[1].load());
            else if (waitingForTerrain)
                Log("bedrock", "initialization ACK sent before terrain; waiting for spawn columns");
        } else {
            game.Loading().spawnPlacementPending = false;
        }
    }

    int bedrock::Session::PlannedChunkRadius() const {
        const auto& loading = game.Loading();
        const bool spawnAreaReady = loading.Initialized() || loading.repeatSpawn;
        return session::RequestedStreamingRadius(loading.chunkRadius, net && net->IsLocalLoopback(),
                                                 spawnAreaReady);
    }

    bool bedrock::Session::RequestChunkRadius() {
        auto& loading = game.Loading();

        proto::RequestChunkRadiusPacket p;
        p.chunkRadius = PlannedChunkRadius();
        p.maxRadius = session::AnnouncedMaxRadius(loading.maxViewDistance);
        Log("bedrock", "RequestChunkRadius {}", p.chunkRadius);
        if (!game.Send(p))
            return false;
        loading.lastRequestedChunkRadius = p.chunkRadius;
        return true;
    }

    bool bedrock::Session::AcknowledgeSpawn() {
        if (game.Movement().runtimeId == 0)
            return false;
        proto::SetLocalPlayerAsInitializedPacket p;
        p.runtimeEntityId = game.Movement().runtimeId;
        Log("bedrock", "SetLocalPlayerAsInitialized");
        if (!game.Send(p))
            return false;
        TraceJoin("spawn acknowledged");
        game.Loading().initializedSent = true;
        return true;
    }

    bool bedrock::Session::SendLoadingScreen(bool start, std::optional<uint32_t> id) {
        proto::ServerboundLoadingScreenPacket p;
        p.type = start ? 1 : 2;
        p.loadingScreenId = id;
        return game.Send(p);
    }

    void bedrock::Session::AcknowledgeDimensionIfReady() {
        const auto& world = game.World();

        if (!world.dimAckPending)
            return;
        const auto destination = game.Movement().Pose();
        const bool local = net && net->IsLocalLoopback();
        const auto arrival = session::DimensionArrivalFor(local, world.dimSpawnAnnounced);
        const bool ready =
            destination.known &&
            session::TerrainFootprintReady(
                destination.x, destination.z, arrival.terrainPadding, [&](int cx, int cz) {
                    return game.ColumnSettled(cx, cz) && (!local || game.NetLevel().HasChunk(cx, cz));
                });
        if (ready || std::chrono::steady_clock::now() - world.dimAckSince > arrival.patience)
            FinishDimensionChange();
    }

    void bedrock::Session::FinishDimensionChange() {
        auto& world = game.World();

        if (!std::exchange(world.dimAckPending, false))
            return;
        Log("startup", "dimension {} acknowledged after {} ms (spawn announced: {})",
            world.dimensionId.load(),
            std::chrono::duration_cast<std::chrono::milliseconds>(std::chrono::steady_clock::now() -
                                                                  world.dimAckSince)
                .count(),
            world.dimSpawnAnnounced);
        game.bedrockPlayer.SendPlayerAction(static_cast<uint32_t>(proto::Action::DimensionChangeAck), 0, 0, 0,
                                            0);
        SendLoadingScreen(false, world.dimLoadingId);
    }
}
