#include "client/systems/multiplayer/session/MovementState.hpp"
#include "util/Env.hpp"
#include "util/Log.hpp"

#include <algorithm>
#include <cmath>

namespace perlin::session {

    uint64_t MovementState::CurrentServerTick() const {
        return serverTick;
    }

    int64_t MovementState::RidingUid() const {
        return ridingUid;
    }

    int64_t MovementState::SelfUid() const {
        return uniqueId;
    }

    PlayerPose MovementState::Pose() const {
        return pose;
    }

    uint64_t MovementState::RuntimeId() const {
        return runtimeId;
    }

    bool MovementState::RidingAsDriver() const {
        return ridingDriver;
    }

    uint64_t MovementState::LastAuthTick() const {
        return authTick;
    }

    bool MovementState::ForgetsTick(uint64_t tick) const {
        constexpr int32_t kLongest = 1000;
        return tick + static_cast<uint64_t>(std::clamp(rewindHistorySize, 1, kLongest)) <= authTick;
    }

    uint64_t MovementState::CorrectionCount() const {
        return correctionsReceived;
    }

    void MovementState::QueueServerMotion(ServerMotion motion) {
        serverMotions.push_back(motion);
        if (PERLIN_ENV("PERLIN_BLOCK_DEBUG"))
            Log("move", "queued_motion depth={} teleport={} correction={} stamped={} tick={} ground={}",
                serverMotions.size(), motion.teleport, motion.correction, motion.stampedVelocity, motion.tick,
                motion.onGround);
    }

    bool MovementState::TakeServerMotion(ServerMotion& out) {
        if (serverMotions.empty())
            return false;
        out = serverMotions.front();
        serverMotions.pop_front();
        return true;
    }

    bool MovementState::TakeVehicleCorrection(VehicleCorrection& out) {
        if (vehicleCorrections.empty())
            return false;
        out = vehicleCorrections.front();
        vehicleCorrections.pop_front();
        return true;
    }

    void MovementState::SetPose(float x, float y, float z, float yaw, float pitch) {
        if (!movement::ValidPlayerPosition(x, y, z) || !std::isfinite(yaw) || !std::isfinite(pitch))
            return;

        pose.x = x;
        pose.y = y;
        pose.z = z;
        pose.yaw = yaw;
        pose.pitch = pitch;
        pose.headYaw = yaw;
        pose.known = true;
    }

    void MovementState::DismountJava() {
        ridingUid = 0;
        ridingDriver = false;
        javaPassengerCount = 0;
        javaPassengerIndex = 0;
    }

    void MovementState::ResetSeat() {
        ownSeatOffset.reset();
        ownRiderRotation = {};
    }

    proto::Vec3F MovementState::HeadPos(const float fallback[3]) const {
        if (!haveLastAuthPos)
            return {fallback[0], fallback[1], fallback[2]};
        return {lastAuthHead[0], lastAuthHead[1], lastAuthHead[2]};
    }

    void MovementState::ResetProtocol() {
        pendingInputFlags.clear();
        pendingBlockActions.clear();
        blockActionGroup = 0;
        pendingTeleportAck = false;
        authTick = 0;
        haveLastAuthPos = false;
        walking = false;
        movePacketsSent = 0;
        armSwing = {};
        predictionSyncCountdown = -1;
    }

    void MovementState::EndBlockActionTick() {
        blockActionGroup++;
    }

    void MovementState::ArmPredictionSync() {
        if (predictionSyncCountdown < 0)
            predictionSyncCountdown = 200;
    }

    void MovementState::QueueInputFlag(uint32_t flag) {
        pendingInputFlags.push_back(flag);
    }
}
