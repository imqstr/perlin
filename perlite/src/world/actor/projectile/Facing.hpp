#pragma once
#include "world/actor/component/Rotation.hpp"
#include "world/actor/component/Velocity.hpp"

#include <cmath>
#include <numbers>

namespace perlin::server::actor {
    // Turns a projectile the way it flies.
    inline void face(Rotation& rotation, const Velocity& velocity) {
        const double flat = std::sqrt(velocity.x * velocity.x + velocity.z * velocity.z);
        rotation.yaw = rotation.headYaw =
            static_cast<float>(std::atan2(-velocity.x, velocity.z) * 180.0 / std::numbers::pi);
        rotation.pitch = static_cast<float>(-std::atan2(velocity.y, flat) * 180.0 / std::numbers::pi);
    }
}
