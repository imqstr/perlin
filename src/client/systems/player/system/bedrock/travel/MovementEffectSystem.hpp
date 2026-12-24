#pragma once
#include "client/systems/player/component/bedrock/Simulated.hpp"
#include "client/systems/player/component/bedrock/StartingEffects.hpp"
#include "util/Ecs.hpp"
#include "world/movement/MovementEffects.hpp"
#include "world/movement/PlayerPhysics.hpp"

namespace perlin::movement {
    using namespace ecs;

    void startMovementEffects(
        Query<ReadWrite<physics::bds::MovementEffects>, Read<StartingEffects>, Has<Simulated>> actors);
    void ageMovementEffects(Query<ReadWrite<physics::bds::MovementEffects>, Has<Simulated>> actors);
}
