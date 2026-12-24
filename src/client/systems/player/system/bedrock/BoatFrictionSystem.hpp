#pragma once
#include "client/systems/player/component/shared/Terrain.hpp"
#include "client/systems/player/component/bedrock/AngularVelocity.hpp"
#include "client/systems/player/component/bedrock/BoatGrip.hpp"
#include "client/systems/player/component/bedrock/Leashed.hpp"
#include "client/systems/player/component/bedrock/OnGround.hpp"
#include "client/systems/player/component/bedrock/Position.hpp"
#include "client/systems/player/component/bedrock/Submersion.hpp"
#include "client/systems/player/component/bedrock/Velocity.hpp"
#include "util/Ecs.hpp"

namespace perlin::movement::vehicle {
    using namespace ecs;

    void slowBoats(Query<ReadWrite<BoatGrip>, ReadWrite<Submersion>, ReadWrite<Velocity>,
                         ReadWrite<AngularVelocity>, Read<Position>, Maybe<Leashed, OnGround>>
                       boats,
                   Shared<Terrain> terrain);
}
