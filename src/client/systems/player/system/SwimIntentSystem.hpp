#pragma once
#include "client/systems/player/component/Flying.hpp"
#include "client/systems/player/component/Headroom.hpp"
#include "client/systems/player/component/Passenger.hpp"
#include "client/systems/player/component/SwimBlocked.hpp"
#include "client/systems/player/component/SwimInput.hpp"
#include "client/systems/player/component/SwimRequest.hpp"
#include "client/systems/player/component/Swimming.hpp"
#include "client/systems/player/component/Upright.hpp"
#include "util/Ecs.hpp"
#include "world/movement/PlayerPhysics.hpp"

namespace perlin::movement {
    using namespace ecs;

    void requestSwimming(
        Query<Read<SwimInput>, Read<Headroom>, Read<physics::State>, Without<Swimming>,
              Maybe<Flying, Upright>>
            walkers,
        Query<Read<SwimInput>, Read<Headroom>, Read<physics::State>, Has<Swimming>, Maybe<Passenger>>
            swimmers,
        Change<SwimRequest> requests, Change<SwimBlocked> blocked);
}
