#pragma once
#include "client/systems/player/component/ArmorFlyEnabled.hpp"
#include "client/systems/player/component/Climbing.hpp"
#include "client/systems/player/component/Flying.hpp"
#include "client/systems/player/component/GlideRequest.hpp"
#include "client/systems/player/component/Gliding.hpp"
#include "client/systems/player/component/Instabuild.hpp"
#include "client/systems/player/component/JumpInput.hpp"
#include "client/systems/player/component/Passenger.hpp"
#include "util/Ecs.hpp"
#include "world/movement/PlayerPhysics.hpp"

namespace perlin::movement {
    using namespace ecs;

    void requestGliding(Query<Read<physics::State>, Read<JumpInput>, Has<ArmorFlyEnabled>,
                              Without<Gliding, Climbing, Flying, Passenger>>
                            ready,
                        Query<Read<Gliding>, Read<physics::State>, Read<JumpInput>,
                              Maybe<ArmorFlyEnabled, Climbing, Flying, Instabuild, Passenger>>
                            gliders,
                        Change<GlideRequest> requests);
}
