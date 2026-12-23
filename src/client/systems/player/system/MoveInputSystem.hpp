#pragma once
#include "client/systems/player/component/Flying.hpp"
#include "client/systems/player/component/SneakInput.hpp"
#include "client/systems/player/component/SneakSpeed.hpp"
#include "client/systems/player/component/Sneaking.hpp"
#include "client/systems/player/component/StickInput.hpp"
#include "client/systems/player/component/Swimming.hpp"
#include "client/systems/player/component/TouchesWater.hpp"
#include "util/Ecs.hpp"
#include "world/movement/PlayerPhysics.hpp"

namespace perlin::movement {
    using namespace ecs;

    void scaleMoveInput(Query<Read<StickInput>, Read<SneakInput>, Read<SneakSpeed>,
                              ReadWrite<physics::MoveVector>, Maybe<Flying, Sneaking, Swimming, TouchesWater>>
                            actors);
}
