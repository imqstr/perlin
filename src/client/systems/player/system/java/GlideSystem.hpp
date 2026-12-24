#pragma once
#include "client/systems/player/component/shared/ArmorFlyEnabled.hpp"
#include "client/systems/player/component/shared/FlightRequest.hpp"
#include "client/systems/player/component/shared/Flying.hpp"
#include "client/systems/player/component/shared/GlideRequest.hpp"
#include "client/systems/player/component/shared/Gliding.hpp"
#include "client/systems/player/component/shared/JumpInput.hpp"
#include "client/systems/player/component/shared/Passenger.hpp"
#include "client/systems/player/component/shared/Spectator.hpp"
#include "client/systems/player/component/java/Asleep.hpp"
#include "client/systems/player/component/shared/Immobile.hpp"
#include "client/systems/player/component/java/Levitation.hpp"
#include "client/systems/player/component/java/ServerGliding.hpp"
#include "client/systems/player/component/java/Vehicle.hpp"
#include "util/Ecs.hpp"
#include "world/movement/PlayerPhysics.hpp"

namespace perlin::movement {
    using namespace ecs;

    void requestJava1122Glide(Query<Read<physics::State>, Read<JumpInput>, Has<ArmorFlyEnabled>,
                                    Without<Flying, JavaVehicle, ServerGliding, Spectator>>
                                  ready,
                              Change<GlideRequest> requests);
    void followServerGlide(Query<Has<ServerGliding>, Without<Asleep, Flying, JavaVehicle>> gliders,
                           Change<Gliding> gliding);

    void endJava1201Glide(Query<Read<physics::State>, Read<Gliding>,
                                Maybe<ArmorFlyEnabled, Flying, Immobile, JavaVehicle, Levitation, Passenger>>
                              gliders,
                          Change<Gliding> gliding);
    void startJava1201Glide(Query<Read<physics::State>, Read<JumpInput>, Has<ArmorFlyEnabled>,
                                  Without<Flying, Gliding, Immobile, JavaVehicle, Levitation, Passenger>,
                                  Maybe<FlightRequest, ServerGliding>>
                                actors,
                            Change<Gliding> gliding, Change<GlideRequest> requests);
}
