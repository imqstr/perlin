#pragma once
#include "client/systems/player/component/bedrock/BounceGravity.hpp"
#include "client/systems/player/component/bedrock/ClimbsWall.hpp"
#include "client/systems/player/component/bedrock/HeldByTeleport.hpp"
#include "client/systems/player/component/bedrock/InsideBlocks.hpp"
#include "client/systems/player/component/bedrock/JumpRequest.hpp"
#include "client/systems/player/component/bedrock/LastRotation.hpp"
#include "client/systems/player/component/bedrock/Look.hpp"
#include "client/systems/player/component/bedrock/MoveRequest.hpp"
#include "client/systems/player/component/bedrock/MoveSweep.hpp"
#include "client/systems/player/component/bedrock/Simulated.hpp"
#include "client/systems/player/component/bedrock/TravelType.hpp"
#include "util/Ecs.hpp"
#include "world/movement/PlayerPhysics.hpp"

namespace perlin::movement {
    using namespace ecs;

    void
    rememberRotation(Query<Read<physics::State>, Read<Look>, ReadWrite<LastRotation>, Has<Simulated>> actors);
    void releaseTeleported(Query<Has<HeldByTeleport, Simulated>> actors, Change<HeldByTeleport> held);
    void endTravel(Change<Travelling> travelling, Change<WaterTravel> water, Change<LavaTravel> lava,
                   Change<GlideTravel> glide, Change<FlightTravel> flight, Change<WalkTravel> walk,
                   Change<JumpRequest> jumps, Change<MoveRequest> moves, Change<MoveSweep> sweeps,
                   Change<BounceGravity> bounces, Change<ClimbsWall> climbers, Change<InsideBlocks> inside);
}
