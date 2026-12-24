#pragma once
#include "client/systems/player/component/shared/Terrain.hpp"
#include "client/systems/player/component/bedrock/vehicle/AngularVelocity.hpp"
#include "client/systems/player/component/bedrock/vehicle/BoatGrip.hpp"
#include "client/systems/player/component/bedrock/vehicle/Leashed.hpp"
#include "client/systems/player/component/bedrock/vehicle/OnGround.hpp"
#include "client/systems/player/component/bedrock/vehicle/Position.hpp"
#include "client/systems/player/component/bedrock/vehicle/Submersion.hpp"
#include "client/systems/player/component/bedrock/vehicle/Velocity.hpp"
#include "util/Ecs.hpp"

namespace perlin::movement::vehicle {
    using namespace ecs;

    void slowBoats(Query<ReadWrite<BoatGrip>, ReadWrite<Submersion>, ReadWrite<Velocity>,
                         ReadWrite<AngularVelocity>, Read<Position>, Maybe<Leashed, OnGround>>
                       boats,
                   Shared<Terrain> terrain);
}
