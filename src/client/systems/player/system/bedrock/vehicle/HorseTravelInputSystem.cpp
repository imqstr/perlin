#include "client/systems/player/system/bedrock/vehicle/HorseTravelInputSystem.hpp"

#include <cmath>

namespace perlin::movement::vehicle {
    namespace {
        // Sideways a horse is half as fast, backwards a quarter.
        TravelIntent intentOf(const RiderInput& rider) {
            float forward = rider.forward, strafe = rider.strafe;
            const float lengthSquared = forward * forward + strafe * strafe;
            if (lengthSquared > 1.0f) {
                const float length = std::sqrt(lengthSquared);
                forward /= length;
                strafe /= length;
            }
            const auto wanted = physics::bds::AttenuateTravelIntent({strafe, 0.0f, forward}, 0.0f).movement;
            return {.forward = wanted.z <= 0.0f ? 0.25f * wanted.z : wanted.z, .strafe = 0.5f * wanted.x};
        }
    }

    void prepareHorseTravel(
        Query<ReadWrite<physics::State>, ReadWrite<TravelIntent>, ReadWrite<ClimbAbility>,
              ReadWrite<physics::Attributes>, Read<RiderInput>, Read<Rotation>, Read<HorseTraits>>
            horses,
        Change<Weightless> weightless) {
        for (const auto [horse, state, intent, climbing, attributes, rider, rotation, traits] :
             horses.each()) {
            state.yaw = rotation.yaw;
            intent = intentOf(rider);
            climbing = {.ladders = traits.canClimb, .walls = traits.climbsWalls};
            if (traits.hasGravity) {
                weightless.remove(horse);
            } else {
                weightless.put(horse);
            }
            attributes.speed = traits.speed;
            attributes.airSpeed = traits.speed * 0.1f;
            attributes.underwaterSpeed = traits.underwaterSpeed;
            attributes.lavaSpeed = traits.lavaSpeed;
        }
    }
}
