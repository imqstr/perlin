#pragma once
#include "client/systems/player/component/bedrock/MoveSweep.hpp"
#include "client/systems/player/component/bedrock/StepsUpOnce.hpp"
#include "client/systems/player/component/bedrock/WasFlying.hpp"
#include "util/Ecs.hpp"
#include "world/movement/PlayerPhysics.hpp"

namespace perlin::movement {
    using namespace ecs;

    void stepUp(Query<Read<physics::State>, ReadWrite<MoveSweep>, Read<physics::Attributes>,
                      Maybe<StepsUpOnce, WasFlying>>
                    actors,
                Change<StepsUpOnce> once);
}
