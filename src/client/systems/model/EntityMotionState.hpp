#pragma once
#include <algorithm>
#include <cstdint>
#include <glm/glm.hpp>

namespace perlin::entity {
    struct EntityMotionState {
        uint64_t runtimeId = 0;
        uint64_t spawnSerial = 0;
        int64_t uniqueId = 0;
        glm::dvec3 pos{0.0};
        glm::dvec3 InterpolatedPosition(double partialTick) const {
            const glm::dvec3 step = pos - prevPos;
            return glm::dot(step, step) > 144.0 ? pos : prevPos + step * std::clamp(partialTick, 0.0, 1.0);
        }
        float yaw = 0, pitch = 0, headYaw = 0;
        bool onGround = true;
        uint32_t moveSerial = 0;
        uint32_t javaVehicleCorrectionSerial = 0;
        uint32_t javaMotionSerial = 0;
        double javaKnockbackResistance = 0;
        glm::dvec3 vel{0.0};
        bool projBlocked = false, projGrounded = false, arrowStopped = false, flightKnown = false;
        glm::vec2 flightAngles{0.0f}, prevFlightAngles{0.0f};
        int arrowShakeTicks = 0, fuseTicks = -1;
        float squish = 0.0f, prevSquish = 0.0f;

        struct Lerp {
            glm::dvec3 pos{0.0};
            float pitch = 0, yaw = 0, headYaw = 0;
            int steps = 0;
            bool forceCompletion = false;
        };
        Lerp lerp, queued;
        bool hasQueued = false;
        glm::dvec3 prevPos{0.0};
        float prevYaw = 0, prevHeadYaw = 0, prevPitch = 0;
        bool ticked = false;

        glm::dvec3 netPos{0.0};
        float netPitch = 0, netYaw = 0, netHeadYaw = 0;
        bool haveNet = false;
    };
}
