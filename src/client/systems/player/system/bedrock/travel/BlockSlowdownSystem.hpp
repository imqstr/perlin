#pragma once
#include "client/systems/player/component/bedrock/Creative.hpp"
#include "client/systems/player/component/bedrock/InsideBlocks.hpp"
#include "client/systems/player/component/bedrock/StuckInBlock.hpp"
#include "client/systems/player/component/bedrock/WasFlying.hpp"
#include "client/systems/player/component/shared/StatusEffects.hpp"
#include "util/Ecs.hpp"
#include "world/movement/PlayerPhysics.hpp"

namespace perlin::movement {
    using namespace ecs;

    void getStuckInBlocks(Query<ReadWrite<physics::State>, Read<InsideBlocks>,
                                Maybe<Creative, StatusEffects, StuckInBlock, WasFlying>>
                              actors,
                          Change<StuckInBlock> stuck);
}
