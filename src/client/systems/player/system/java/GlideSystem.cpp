#include "client/systems/player/system/java/GlideSystem.hpp"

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

    void endJava1201Glide(Query<Read<physics::State>, Read<Gliding>,
                                Maybe<ArmorFlyEnabled, Flying, Immobile, JavaVehicle, Levitation, Passenger>>
                              gliders,
                          Change<Gliding> gliding) {
        for (const auto [actor, state, glide] : gliders.each()) {
            if (!gliders.has<ArmorFlyEnabled>(actor) ||
                gliders.hasAny<Flying, Immobile, JavaVehicle, Levitation, Passenger>(actor) ||
                state.onGround || state.inWater) {
                gliding.remove(actor);
            }
        }
    }

    void startJava1201Glide(Query<Read<physics::State>, Read<JumpInput>, Has<ArmorFlyEnabled>,
                                  Without<Flying, Gliding, Immobile, JavaVehicle, Levitation, Passenger>,
                                  Maybe<FlightRequest, ServerGliding>>
                                actors,
                            Change<Gliding> gliding, Change<GlideRequest> requests) {
        for (const auto [actor, state, jump] : actors.each()) {
            if (state.onGround || state.inWater) {
                continue;
            }
            if (actors.has<ServerGliding>(actor)) {
                gliding.put(actor);
            } else if (jump.pressed && !state.onClimbable && !actors.has<FlightRequest>(actor)) {
                requests.put(actor, GlideRequest::Start);
                gliding.put(actor);
            }
        }
    }
}
