#pragma once
#include "client/systems/player/component/bedrock/MoveSweep.hpp"
#include "util/Ecs.hpp"
#include "world/movement/PlayerPhysics.hpp"

namespace perlin::movement {
    using namespace ecs;

    void finishMove(Query<ReadWrite<physics::State>, Read<MoveSweep>> actors);
}
