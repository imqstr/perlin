#pragma once
#include "client/systems/player/component/bedrock/InsideBlocks.hpp"
#include "client/systems/player/component/bedrock/WasFlying.hpp"
#include "util/Ecs.hpp"
#include "world/movement/PlayerPhysics.hpp"

namespace perlin::movement {
    using namespace ecs;

    void riseInBubbles(Query<ReadWrite<physics::State>, Read<InsideBlocks>, Without<WasFlying>> actors);
}
