#pragma once
#include "client/systems/player/component/Flying.hpp"
#include "client/systems/player/component/HeadInWater.hpp"
#include "client/systems/player/component/Headroom.hpp"
#include "client/systems/player/component/Hungry.hpp"
#include "client/systems/player/component/LookHeight.hpp"
#include "client/systems/player/component/OpenAbove.hpp"
#include "client/systems/player/component/Passenger.hpp"
#include "client/systems/player/component/SprintWish.hpp"
#include "client/systems/player/component/StickInput.hpp"
#include "client/systems/player/component/SwimBlocked.hpp"
#include "client/systems/player/component/SwimRequest.hpp"
#include "client/systems/player/component/Swimming.hpp"
#include "client/systems/player/component/TouchesWater.hpp"
#include "client/systems/player/component/Upright.hpp"
#include "util/Ecs.hpp"
#include "world/movement/PlayerPhysics.hpp"

namespace perlin::movement {
    using namespace ecs;

    void requestSwimming(Query<Read<StickInput>, Read<LookHeight>, Read<Headroom>, Read<physics::State>,
                               Without<Swimming>, Maybe<Flying, HeadInWater, OpenAbove, SprintWish, Upright>>
                             walkers,
                         Query<Read<StickInput>, Read<physics::MoveVector>, Read<Headroom>,
                               Read<physics::State>, Has<Swimming>, Maybe<Hungry, Passenger, TouchesWater>>
                             swimmers,
                         Change<SwimRequest> requests, Change<SwimBlocked> blocked);
}
