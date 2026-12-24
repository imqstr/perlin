#pragma once
#include "client/systems/player/component/bedrock/MoveSweep.hpp"
#include "client/systems/player/component/bedrock/StepsUpOnce.hpp"
#include "client/systems/player/component/shared/Flying.hpp"
#include "util/Ecs.hpp"
#include "world/movement/PlayerPhysics.hpp"

namespace perlin::movement {
    using namespace ecs;

    void stepUp(Query<Read<physics::State>, ReadWrite<MoveSweep>, Read<physics::Attributes>,
                      Maybe<Flying, StepsUpOnce>>
                    actors,
                Change<StepsUpOnce> once);
}
