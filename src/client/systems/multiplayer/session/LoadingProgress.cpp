#include "client/systems/multiplayer/session/LoadingProgress.hpp"
#include "util/Platform.hpp"

#include <algorithm>

namespace perlin::session {

    bool LoadingProgress::Initialized() const {
        return initializedSent && !spawnPlacementPending;
    }

    int LoadingProgress::RequestedRadius() const {
        return chunkRadius;
    }

    int LoadingProgress::GrantedRadius() const {
        return grantedRadius;
    }

    bool LoadingProgress::HasStartPosition() const {
        return haveStartPos;
    }

    void LoadingProgress::GetStartPosition(float out[3]) const {
        out[0] = startPos[0];
        out[1] = startPos[1];
        out[2] = startPos[2];
    }

    bool LoadingProgress::HasSpawn() const {
        return gotSpawn;
    }

    int LoadingProgress::ChunksReceived() const {
        return chunksReceived;
    }

    void LoadingProgress::ResetSpawn() {
        startGameSeen = false;
        spawnSeen = false;
        repeatSpawn = false;
    }

    void LoadingProgress::ResetPlacement() {
        initializedSent = false;
        spawnPlacementPending = false;
        spawnPoseConfirmed = false;
    }

    void LoadingProgress::SetChunkRadius(int radius) {
        chunkRadius = platform::kAndroidArm32
                          ? std::clamp(radius, 2, platform::kAndroidArm32MaxRenderDistance)
                          : radius;
    }
}
