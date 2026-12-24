#pragma once
#include "client/systems/player/component/bedrock/Creative.hpp"
#include "client/systems/player/component/bedrock/FlySpeed.hpp"
#include "client/systems/player/component/bedrock/HeldByTeleport.hpp"
#include "client/systems/player/component/bedrock/JumpDelay.hpp"
#include "client/systems/player/component/bedrock/MoveRequest.hpp"
#include "client/systems/player/component/bedrock/NoClip.hpp"
#include "client/systems/player/component/bedrock/TravelType.hpp"
#include "client/systems/player/component/shared/Flying.hpp"
#include "client/systems/player/component/shared/JumpInput.hpp"
#include "client/systems/player/component/shared/SneakInput.hpp"
#include "util/Ecs.hpp"
#include "world/movement/PlayerPhysics.hpp"

namespace perlin::movement {
    using namespace ecs;

    void
    steerFlight(Query<ReadWrite<physics::State>, Read<physics::MoveVector>, Read<FlySpeed>, Read<JumpInput>,
                      Read<SneakInput>, Has<Flying, Travelling>, Without<HeldByTeleport>, Maybe<Creative>>
                    flyers);
    // A flyer who stands still would count as walking on the ground.
    void leaveGround(Query<ReadWrite<physics::State>, Has<FlightTravel>> flyers);
    void
    flyThroughBlocks(Query<ReadWrite<physics::State>, Read<MoveRequest>, Has<FlightTravel, NoClip>> flyers,
                     Change<MoveRequest> requests, Change<JumpDelay> delays);
}
