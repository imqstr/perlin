#pragma once
#include "client/systems/player/component/Terrain.hpp"
#include "client/systems/player/vehicle/component/BoatSize.hpp"
#include "client/systems/player/vehicle/component/OnGround.hpp"
#include "client/systems/player/vehicle/component/Position.hpp"
#include "client/systems/player/vehicle/component/Velocity.hpp"
#include "util/Ecs.hpp"
#include "world/movement/Collision.hpp"

namespace perlin::movement::vehicle {
    using namespace ecs;

    void moveBoats(Query<ReadWrite<Position>, ReadWrite<Velocity>, ReadWrite<physics::bds::RecoveryState>,
                         Read<BoatSize>, Maybe<OnGround>>
                       boats,
                   Shared<Terrain> terrain, Change<OnGround> onGround);
}
