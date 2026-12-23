#include "client/systems/player/system/JavaGlideSystem.hpp"

namespace perlin::movement {
    void requestJava1122Glide(Query<Read<physics::State>, Read<JumpInput>, Has<ArmorFlyEnabled>,
                                    Without<Flying, JavaVehicle, ServerGliding, Spectator>>
                                  ready,
                              Change<GlideRequest> requests) {
        for (const auto [actor, state, jump] : ready.each()) {
            if (jump.pressed && !state.onGround && state.vy < 0) {
                requests.put(actor, GlideRequest::Start);
            }
        }
    }

    void followServerGlide(Query<Has<ServerGliding>, Without<Asleep, Flying, JavaVehicle>> gliders,
                           Change<Gliding> gliding) {
        gliding.clear();
        for (const auto [actor] : gliders.each()) {
            gliding.put(actor);
        }
    }

    void glideJava1201(
        Query<Read<physics::State>, Read<JumpInput>, Read<StatusEffects>, Has<ArmorFlyEnabled>,
              Without<Flying, Immobile, JavaVehicle, Passenger>, Maybe<FlightRequest, ServerGliding>>
            actors,
        Change<Gliding> gliding, Change<GlideRequest> requests) {
        gliding.clear();
        for (const auto [actor, state, jump, effects] : actors.each()) {
            if (state.onGround || state.inWater || effects.levitation) {
                continue;
            }
            if (state.gliding || actors.has<ServerGliding>(actor)) {
                gliding.put(actor);
            } else if (jump.pressed && !state.onClimbable && !actors.has<FlightRequest>(actor)) {
                requests.put(actor, GlideRequest::Start);
                gliding.put(actor);
            }
        }
    }
}
