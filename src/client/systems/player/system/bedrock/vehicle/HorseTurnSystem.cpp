#include "client/systems/player/system/bedrock/vehicle/HorseTurnSystem.hpp"

#include "util/Angles.hpp"

#include <algorithm>
#include <cmath>

namespace perlin::movement::vehicle {
    void turnHorses(Query<ReadWrite<Rotation>, Read<RiderInput>, Has<Horse>> horses) {
        for (const auto [horse, rotation, rider] : horses.each()) {
            const float remaining = math::WrapDegrees(rider.yaw - rotation.yaw);
            const float limit = std::min(45.0f, std::fabs(remaining));
            const float ease = std::max(0.18f, (45.0f - limit) / 90.0f) * 0.7f;
            rotation.yaw = math::WrapDegrees(remaining * ease + rotation.yaw);
            rotation.pitch = math::WrapDegrees(rider.pitch * 0.5f);
        }
    }
}
