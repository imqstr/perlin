#pragma once
#include "client/systems/multiplayer/session/Views.hpp"
#include <atomic>
#include <chrono>

namespace perlin::session {
    struct LoadingProgress {
        bool Initialized() const;
        int RequestedRadius() const;
        int GrantedRadius() const;
        bool HasStartPosition() const;
        void GetStartPosition(float out[3]) const;
        bool HasSpawn() const;
        int ChunksReceived() const;

        void SetChunkRadius(int radius);
        void ResetSpawn();
        void ResetPlacement();

        int maxViewDistance = 32;
        int grantedRadius = 0;

        bool gotSpawn = false;

        bool initializedSent = false;
        bool startGameSeen = false;
        bool spawnSeen = false;
        bool repeatSpawn = false;
        bool spawnPoseConfirmed = false;
        bool spawnPlacementNeedsPose = false;
        bool spawnPlacementPending = false;
        std::chrono::steady_clock::time_point spawnAt;
        std::chrono::steady_clock::time_point startGameAt;
        // Shared with the chunk worker.
        std::atomic<int> chunksReceived{0};
        std::atomic<int> viewCenterChunk[2] = {0, 0};
        int viewRadiusChunks = 0;

        float startPos[3] = {0, 0, 0};
        bool haveStartPos = false;

        int chunkRadius = 8;

        int lastRequestedChunkRadius = 0;
    };
}
