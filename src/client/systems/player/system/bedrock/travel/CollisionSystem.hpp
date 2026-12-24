#pragma once
#include "client/systems/player/component/bedrock/ClimbAbility.hpp"
#include "client/systems/player/component/bedrock/ForcedSneak.hpp"
#include "client/systems/player/component/bedrock/MoveRequest.hpp"
#include "client/systems/player/component/bedrock/MoveSweep.hpp"
#include "client/systems/player/component/bedrock/ScaffoldingContact.hpp"
#include "client/systems/player/component/bedrock/SeeksSpace.hpp"
#include "client/systems/player/component/bedrock/SeenObstacles.hpp"
#include "client/systems/player/component/bedrock/TravelType.hpp"
#include "client/systems/player/component/shared/Flying.hpp"
#include "client/systems/player/component/shared/SneakInput.hpp"
#include "client/systems/player/component/shared/Terrain.hpp"
#include "util/Ecs.hpp"
#include "world/movement/Collision.hpp"
#include "world/movement/PlayerPhysics.hpp"

namespace perlin::movement {
    using namespace ecs;

    void findObstacles(
        Query<Read<physics::State>, Read<MoveRequest>, Read<physics::Attributes>, Read<ClimbAbility>,
              Maybe<FlightTravel, Flying, ForcedSneak, RememberedObstacles, ScaffoldingContact, SneakInput>>
            actors,
        Shared<Terrain> terrain, Change<MoveSweep> sweeps, Change<SeenObstacles> seen);
    void collideWithBlocks(
        Query<ReadWrite<MoveSweep>, ReadWrite<physics::bds::RecoveryState>, Maybe<SeeksSpace>> actors);
}
