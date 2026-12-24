#pragma once
#include "client/systems/player/component/shared/Terrain.hpp"
#include "client/systems/player/component/bedrock/vehicle/BoatSize.hpp"
#include "client/systems/player/component/bedrock/vehicle/OnGround.hpp"
#include "client/systems/player/component/bedrock/vehicle/Position.hpp"
#include "client/systems/player/component/bedrock/vehicle/Velocity.hpp"
#include "util/Ecs.hpp"
#include "world/movement/Collision.hpp"

namespace perlin::movement::vehicle {
    using namespace ecs;

    void moveBoats(Query<ReadWrite<Position>, ReadWrite<Velocity>, ReadWrite<physics::bds::RecoveryState>,
                         Read<BoatSize>, Maybe<OnGround>>
                       boats,
                   Shared<Terrain> terrain, Change<OnGround> onGround);
}
