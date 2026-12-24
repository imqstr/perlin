#pragma once
#include "client/systems/player/component/bedrock/HeldByTeleport.hpp"
#include "client/systems/player/component/bedrock/MoveAttempt.hpp"
#include "client/systems/player/component/bedrock/MoveRequest.hpp"
#include "client/systems/player/component/bedrock/StuckInBlock.hpp"
#include "client/systems/player/component/bedrock/TravelType.hpp"
#include "util/Ecs.hpp"
#include "world/movement/PlayerPhysics.hpp"

namespace perlin::movement {
    using namespace ecs;

    // The move of this tick, cut short by the block that the actor is stuck in.
    void requestMove(
        Query<ReadWrite<physics::State>, Has<Travelling>, Without<HeldByTeleport>, Maybe<StuckInBlock>>
            actors,
        Change<MoveRequest> requests, Change<MoveAttempt> attempts, Change<StuckInBlock> stuck);
}
