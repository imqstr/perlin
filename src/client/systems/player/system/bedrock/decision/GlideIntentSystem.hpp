#pragma once
#include "client/systems/player/component/shared/ArmorFlyEnabled.hpp"
#include "client/systems/player/component/bedrock/Climbing.hpp"
#include "client/systems/player/component/shared/Flying.hpp"
#include "client/systems/player/component/shared/GlideRequest.hpp"
#include "client/systems/player/component/shared/Gliding.hpp"
#include "client/systems/player/component/bedrock/Instabuild.hpp"
#include "client/systems/player/component/bedrock/TouchesWater.hpp"
#include "client/systems/player/component/shared/JumpInput.hpp"
#include "client/systems/player/component/shared/Passenger.hpp"
#include "util/Ecs.hpp"
#include "world/movement/PlayerPhysics.hpp"

namespace perlin::movement {
    using namespace ecs;

    void requestGliding(Query<Read<physics::State>, Read<JumpInput>, Has<ArmorFlyEnabled>,
                              Without<Gliding, Climbing, Flying, Passenger, TouchesWater>>
                            ready,
                        Query<Read<Gliding>, Read<physics::State>, Read<JumpInput>,
                              Maybe<ArmorFlyEnabled, Climbing, Flying, Instabuild, Passenger, TouchesWater>>
                            gliders,
                        Change<GlideRequest> requests);
}
