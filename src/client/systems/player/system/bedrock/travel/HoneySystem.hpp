#pragma once
#include "client/systems/player/component/bedrock/InsideBlocks.hpp"
#include "util/Ecs.hpp"
#include "world/movement/PlayerPhysics.hpp"

namespace perlin::movement {
    using namespace ecs;

    void slideOnHoney(Query<ReadWrite<physics::State>, Read<InsideBlocks>> actors);
}
