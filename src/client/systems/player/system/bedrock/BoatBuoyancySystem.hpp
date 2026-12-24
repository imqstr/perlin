#pragma once
#include "client/systems/player/component/shared/Terrain.hpp"
#include "client/systems/player/component/bedrock/Boat.hpp"
#include "client/systems/player/component/bedrock/Leashed.hpp"
#include "client/systems/player/component/bedrock/Position.hpp"
#include "client/systems/player/component/bedrock/Velocity.hpp"
#include "client/systems/player/component/bedrock/WaveClock.hpp"
#include "util/Ecs.hpp"

namespace perlin::movement::vehicle {
    using namespace ecs;

    void floatBoats(
        Query<ReadWrite<Velocity>, ReadWrite<WaveClock>, Read<Position>, Has<Boat>, Maybe<Leashed>> boats,
        Shared<Terrain> terrain);
}
