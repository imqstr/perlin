#pragma once
#include "client/systems/player/component/bedrock/ClimbAbility.hpp"
#include "client/systems/player/component/bedrock/Climbing.hpp"
#include "client/systems/player/component/bedrock/ClimbsWall.hpp"
#include "client/systems/player/component/bedrock/HeldByTeleport.hpp"
#include "client/systems/player/component/bedrock/JumpRequest.hpp"
#include "client/systems/player/component/bedrock/TravelType.hpp"
#include "client/systems/player/component/shared/Flying.hpp"
#include "client/systems/player/component/shared/SneakInput.hpp"
#include "client/systems/player/component/shared/Terrain.hpp"
#include "util/Ecs.hpp"
#include "world/movement/PlayerPhysics.hpp"

namespace perlin::movement {
    using namespace ecs;

    void senseClimbing(Query<Read<physics::State>, Read<ClimbAbility>> actors, Shared<Terrain> terrain,
                       Change<Climbing> climbing);
    void holdLadder(Query<ReadWrite<physics::State>, Read<ClimbAbility>, Has<Travelling>> actors,
                    Shared<Terrain> terrain);
    void climbUp(Query<ReadWrite<physics::State>, Read<JumpRequest>, Without<HeldByTeleport>> actors);
    void slowOnLadder(Query<ReadWrite<physics::State>, Has<WalkTravel>, Maybe<Flying, SneakInput>> actors,
                      Shared<Terrain> terrain);
    void climbWalls(Query<ReadWrite<physics::State>, Read<ClimbAbility>, Has<WalkTravel>> actors,
                    Shared<Terrain> terrain, Change<ClimbsWall> climbers);
}
