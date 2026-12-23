#include "client/systems/player/system/bedrock/HorseTravelInputSystem.hpp"

#include <cmath>

namespace perlin::movement::vehicle {
    namespace {
        // Sideways a horse is half as fast, backwards a quarter.
        physics::bds::Float3 intentOf(const RiderInput& rider) {
            float forward = rider.forward, strafe = rider.strafe;
            const float lengthSquared = forward * forward + strafe * strafe;
            if (lengthSquared > 1.0f) {
                const float length = std::sqrt(lengthSquared);
                forward /= length;
                strafe /= length;
            }
            const auto wanted = physics::bds::AttenuateTravelIntent({strafe, 0.0f, forward}, 0.0f).movement;
            return {0.5f * wanted.x, wanted.y, wanted.z <= 0.0f ? 0.25f * wanted.z : wanted.z};
        }
    }

    void prepareHorseTravel(
        Query<ReadWrite<physics::State>, ReadWrite<physics::Input>, ReadWrite<physics::Attributes>,
              Read<RiderInput>, Read<Rotation>, Read<HorseTraits>>
            horses) {
        for (const auto [horse, state, input, attributes, rider, rotation, traits] : horses.each()) {
            state.yaw = rotation.yaw;
            input.mobIntent = intentOf(rider);
            input.pitch = rotation.pitch;
            input.canClimb = traits.canClimb;
            input.wallClimbing = traits.climbsWalls;
            input.gravity.hasGravity = traits.hasGravity;
            attributes.speed = traits.speed;
            attributes.airSpeed = traits.speed * 0.1f;
            attributes.underwaterSpeed = traits.underwaterSpeed;
            attributes.lavaSpeed = traits.lavaSpeed;
        }
    }
}
