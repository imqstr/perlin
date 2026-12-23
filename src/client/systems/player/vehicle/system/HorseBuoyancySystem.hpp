#pragma once
#include "client/systems/player/component/Terrain.hpp"
#include "client/systems/player/vehicle/component/Horse.hpp"
#include "client/systems/player/vehicle/component/WaveClock.hpp"
#include "util/Ecs.hpp"
#include "world/movement/PlayerPhysics.hpp"

namespace perlin::movement::vehicle {
    using namespace ecs;

    void floatHorses(Query<ReadWrite<physics::State>, ReadWrite<WaveClock>, Has<Horse>> horses,
                     Shared<Terrain> terrain);
}
