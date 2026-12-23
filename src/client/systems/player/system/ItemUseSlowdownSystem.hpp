#pragma once
#include "client/systems/player/component/ItemUseSlowdown.hpp"
#include "util/Ecs.hpp"
#include "world/movement/PlayerPhysics.hpp"

namespace perlin::movement {
    using namespace ecs;

    void slowItemUse(Query<Read<ItemUseSlowdown>, ReadWrite<physics::MoveVector>> users);
}
