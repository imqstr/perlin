#pragma once
#include "client/systems/player/component/Terrain.hpp"
#include "client/systems/player/vehicle/component/Boat.hpp"
#include "client/systems/player/vehicle/component/Leashed.hpp"
#include "client/systems/player/vehicle/component/Position.hpp"
#include "client/systems/player/vehicle/component/Velocity.hpp"
#include "client/systems/player/vehicle/component/WaveClock.hpp"
#include "util/Ecs.hpp"

namespace perlin::movement::vehicle {
    using namespace ecs;

    void floatBoats(
        Query<ReadWrite<Velocity>, ReadWrite<WaveClock>, Read<Position>, Has<Boat>, Maybe<Leashed>> boats,
        Shared<Terrain> terrain);
}
