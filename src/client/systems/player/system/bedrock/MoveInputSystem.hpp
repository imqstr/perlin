#pragma once
#include "client/systems/player/component/shared/Flying.hpp"
#include "client/systems/player/component/shared/SneakInput.hpp"
#include "client/systems/player/component/bedrock/SneakSpeed.hpp"
#include "client/systems/player/component/shared/Sneaking.hpp"
#include "client/systems/player/component/bedrock/StickInput.hpp"
#include "client/systems/player/component/shared/Swimming.hpp"
#include "client/systems/player/component/bedrock/TouchesWater.hpp"
#include "util/Ecs.hpp"
#include "world/movement/PlayerPhysics.hpp"

namespace perlin::movement {
    using namespace ecs;

    void scaleMoveInput(Query<Read<StickInput>, Read<SneakInput>, Read<SneakSpeed>,
                              ReadWrite<physics::MoveVector>, Maybe<Flying, Sneaking, Swimming, TouchesWater>>
                            actors);
}
