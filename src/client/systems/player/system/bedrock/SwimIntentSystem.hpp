#pragma once
#include "client/systems/player/component/shared/Flying.hpp"
#include "client/systems/player/component/bedrock/HeadInWater.hpp"
#include "client/systems/player/component/bedrock/Headroom.hpp"
#include "client/systems/player/component/shared/Hungry.hpp"
#include "client/systems/player/component/bedrock/LookHeight.hpp"
#include "client/systems/player/component/bedrock/OpenAbove.hpp"
#include "client/systems/player/component/shared/Passenger.hpp"
#include "client/systems/player/component/bedrock/SprintWish.hpp"
#include "client/systems/player/component/bedrock/StickInput.hpp"
#include "client/systems/player/component/bedrock/SwimBlocked.hpp"
#include "client/systems/player/component/bedrock/SwimRequest.hpp"
#include "client/systems/player/component/shared/Swimming.hpp"
#include "client/systems/player/component/bedrock/TouchesWater.hpp"
#include "client/systems/player/component/bedrock/Upright.hpp"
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
