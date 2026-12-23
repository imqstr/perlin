#pragma once
#include "client/systems/actor/BedrockRiderRotation.hpp"
#include "client/systems/multiplayer/session/Views.hpp"
#include "client/systems/multiplayer/MoveInput.hpp"
#include <array>
#include <atomic>
#include <chrono>
#include <deque>
#include <optional>
#include <vector>

namespace perlin::session {
    struct MovementState {
        uint64_t CurrentServerTick() const;
        int64_t RidingUid() const;
        int64_t SelfUid() const;
        bool GetSpawnPosition(float out[3]) const;
        PlayerPose Pose() const;
        uint64_t RuntimeId() const;
        bool RidingAsDriver() const;
        uint64_t LastAuthTick() const;
        uint64_t CorrectionCount() const;

        // Where the server last heard the player's head, or the fallback before the first movement.
        proto::Vec3F HeadPos(const float fallback[3]) const;

        void SetPose(float x, float y, float z, float yaw, float pitch);
        void QueueServerMotion(ServerMotion motion);
        bool TakeServerMotion(ServerMotion& out);
        bool TakeVehicleCorrection(VehicleCorrection& out);
        void QueueInputFlag(uint32_t flag);
        void EndBlockActionTick();
        void ArmPredictionSync();
        void DismountJava();
        void ResetSeat();
        void ResetProtocol();

        PlayerPose pose;
        uint64_t runtimeId = 0;
        int64_t uniqueId = 0;
        // The chunk worker logs it.
        std::atomic<uint64_t> authTick{0};
        uint64_t serverTick = 0;
        int32_t rewindHistorySize = 0;
        float lastAuthPos[3] = {0, 0, 0};
        float lastAuthHead[3] = {0, 0, 0};
        bool haveLastAuthPos = false;

        bool pendingTeleportAck = false;
        std::vector<uint32_t> pendingInputFlags;

        std::chrono::steady_clock::time_point lastSwingAt;
        std::deque<movement::BlockActionData> pendingBlockActions;
        uint32_t blockActionGroup = 0;
        std::deque<ServerMotion> serverMotions;

        uint64_t movePacketsSent = 0;
        uint64_t correctionsReceived = 0;
        int predictionSyncCountdown = -1;

        int64_t ridingUid = 0;
        int javaPassengerIndex = 0, javaPassengerCount = 0;
        bool ridingDriver = false;
        uint64_t predictedVehicleRuntime = 0;
        std::optional<std::array<float, 3>> ownSeatOffset;
        entity::BedrockRiderRotation ownRiderRotation;

        std::deque<VehicleCorrection> vehicleCorrections;
    };
}
