#include "client/systems/multiplayer/GameSession.hpp"
#include "util/Log.hpp"
#include "util/Env.hpp"
#include <cmath>

namespace perlin {
    void GameSession::ResetMovementProtocolState() {
        motionState.pendingInputFlags.clear();
        motionState.pendingBlockActions.clear();
        motionState.blockActionGroup = 0;
        motionState.pendingTeleportAck = false;
        loadProgress.initializedSent = false;
        loadProgress.spawnPlacementPending = false;
        loadProgress.spawnPoseConfirmed = false;
        motionState.authTick = 0;
        motionState.haveLastAuthPos = false;
        motionState.movePacketsSent = 0;
        Player().predictionSyncCountdown = -1;
    }

    void GameSession::QueueTeleportAcknowledgment() {
        motionState.pendingTeleportAck = true;
    }

    void GameSession::QueueServerMotion(ServerMotion motion) {
        motionState.serverMotions.push_back(motion);
        if (PERLIN_ENV("PERLIN_BLOCK_DEBUG"))
            Log("move", "queued_motion depth={} teleport={} correction={} stamped={} tick={} ground={}",
                motionState.serverMotions.size(), motion.teleport, motion.correction, motion.stampedVelocity,
                motion.tick, motion.onGround);
    }

    bool GameSession::TakeServerMotion(ServerMotion& out) {
        if (motionState.serverMotions.empty())
            return false;
        out = motionState.serverMotions.front();
        motionState.serverMotions.pop_front();
        return true;
    }

    bool GameSession::TakeVehicleCorrection(VehicleCorrection& out) {
        if (motionState.vehicleCorrections.empty())
            return false;
        out = motionState.vehicleCorrections.front();
        motionState.vehicleCorrections.pop_front();
        return true;
    }

    void GameSession::SetPose(float x, float y, float z, float yaw, float pitch) {
        if (!movement::ValidPlayerPosition(x, y, z) || !std::isfinite(yaw) || !std::isfinite(pitch))
            return;

        motionState.pose.x = x;
        motionState.pose.y = y;
        motionState.pose.z = z;
        motionState.pose.yaw = yaw;
        motionState.pose.pitch = pitch;
        motionState.pose.headYaw = yaw;
        motionState.pose.known = true;
    }

    void session::MovementState::DismountJava() {
        ridingUid = 0;
        ridingDriver = false;
        javaPassengerCount = 0;
        javaPassengerIndex = 0;
    }

    void session::MovementState::ResetSeat() {
        ownSeatOffset.reset();
        ownRiderRotation = {};
    }

    proto::Vec3F GameSession::HeadPos(const float fallback[3]) const {
        if (!motionState.haveLastAuthPos)
            return {fallback[0], fallback[1], fallback[2]};
        return {motionState.lastAuthHead[0], motionState.lastAuthHead[1], motionState.lastAuthHead[2]};
    }

    void GameSession::EndBlockActionTick() {
        motionState.blockActionGroup++;
    }

    std::optional<std::array<float, 3>> GameSession::OwnSeatOffset() const {
        return motionState.ownSeatOffset;
    }

    entity::BedrockRiderRotation GameSession::OwnRiderRotation() const {
        return motionState.ownRiderRotation;
    }

    void GameSession::SetPredictedVehicle(uint64_t runtime) {
        motionState.predictedVehicleRuntime = runtime;
    }

    void GameSession::ArmPredictionSync() {
        if (Player().predictionSyncCountdown < 0)
            Player().predictionSyncCountdown = 200;
    }

    void GameSession::QueueInputFlag(uint32_t flag) {
        motionState.pendingInputFlags.push_back(flag);
    }
}
