#include "client/systems/player/system/bedrock/travel/TravelIntentSystem.hpp"

#include "world/movement/PhysicsNumerics.hpp"

#include <cmath>

namespace perlin::movement {
    void intendTravel(Query<Read<physics::MoveVector>, Has<Travelling>> actors,
                      Change<TravelIntent> intents) {
        for (const auto [actor, move] : actors.each()) {
            float forward = move.forward, strafe = move.strafe;
            const float lengthSq = forward * forward + strafe * strafe;
            if (lengthSq > 1.0f) {
                const float length = std::sqrt(lengthSq);
                forward /= length;
                strafe /= length;
            }
            const auto intent = physics::bds::AttenuateTravelIntent({strafe, 0.0f, forward}, 0.0f).movement;
            intents.put(actor, {.forward = intent.z, .strafe = intent.x});
        }
    }
}
