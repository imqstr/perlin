#pragma once
#include "client/systems/replay/PacketRecording.hpp"
#include "client/systems/replay/ReplayFormat.hpp"
#include "network/bedrock/PlayerEyeHeight.hpp"
#include <algorithm>
#include <cmath>
#include <cstring>

namespace perlin::replay {
    inline constexpr double kMaxPoseGapMs = 600.0;
    inline Pose InterpolateReplayPose(const Pose& a, double aMs, const Pose& b, double bMs, double atMs) {
        constexpr double kMinPoseGapMs = 0.5;
        constexpr float kMaxStepSquared = 64.0f;
        const double spanMs = bMs - aMs;
        if (!a.known || !b.known || spanMs <= kMinPoseGapMs || spanMs > kMaxPoseGapMs)
            return a;
        const float dx = b.x - a.x, dy = b.y - a.y, dz = b.z - a.z;
        if (dx * dx + dy * dy + dz * dz > kMaxStepSquared)
            return a; // teleport, not a camera pan
        const float t = static_cast<float>(std::clamp((atMs - aMs) / spanMs, 0.0, 1.0));
        const auto angle = [t](float from, float to) {
            return from + std::remainder(to - from, 360.0f) * t;
        };
        return {a.x + dx * t, a.y + dy * t, a.z + dz * t, angle(a.yaw, b.yaw), angle(a.pitch, b.pitch), true};
    }
    // Version 1 metadata stores the session's feet position. AuthInput stores
    // the protocol eye position, which is also the camera-space replay pose.
    inline Pose StartEyePose(Pose feet) {
        if (feet.known)
            feet.y += kPlayerEyeHeight;
        return feet;
    }
    inline bool ReadAuthInputPose(const RecordView& record, Pose& out) {
        // Version 1 archives store the Bedrock packet prefix directly.
        float fields[5];
        static_assert(sizeof(fields) == 20);
        if (record.dir != Dir::ToServer || record.id != recording::kPoseRecord ||
            record.body.size() < sizeof(fields))
            return false;
        std::memcpy(fields, record.body.data(), sizeof(fields));
        for (const float value : fields)
            if (!std::isfinite(value))
                return false;
        const auto& [pitch, yaw, x, y, z] = fields;
        out = {x, y, z, yaw, pitch, true};
        return true;
    }
}
