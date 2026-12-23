#pragma once
#include "client/systems/player/component/Terrain.hpp"
#include "client/systems/player/vehicle/component/AngularVelocity.hpp"
#include "client/systems/player/vehicle/component/BoatGrip.hpp"
#include "client/systems/player/vehicle/component/Leashed.hpp"
#include "client/systems/player/vehicle/component/OnGround.hpp"
#include "client/systems/player/vehicle/component/Position.hpp"
#include "client/systems/player/vehicle/component/Submersion.hpp"
#include "client/systems/player/vehicle/component/Velocity.hpp"
#include "util/Ecs.hpp"

namespace perlin::movement::vehicle {
    using namespace ecs;

    void slowBoats(Query<ReadWrite<BoatGrip>, ReadWrite<Submersion>, ReadWrite<Velocity>,
                         ReadWrite<AngularVelocity>, Read<Position>, Maybe<Leashed, OnGround>>
                       boats,
                   Shared<Terrain> terrain);
}
