#pragma once
#include "client/systems/player/component/shared/Terrain.hpp"
#include "client/systems/player/component/bedrock/vehicle/Boat.hpp"
#include "client/systems/player/component/bedrock/vehicle/Leashed.hpp"
#include "client/systems/player/component/bedrock/vehicle/Position.hpp"
#include "client/systems/player/component/bedrock/vehicle/Velocity.hpp"
#include "client/systems/player/component/bedrock/vehicle/WaveClock.hpp"
#include "util/Ecs.hpp"

namespace perlin::movement::vehicle {
    using namespace ecs;

    void floatBoats(
        Query<ReadWrite<Velocity>, ReadWrite<WaveClock>, Read<Position>, Has<Boat>, Maybe<Leashed>> boats,
        Shared<Terrain> terrain);
}
