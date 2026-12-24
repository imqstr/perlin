#pragma once
#include "client/systems/player/component/shared/Terrain.hpp"
#include "client/systems/player/component/bedrock/vehicle/Horse.hpp"
#include "client/systems/player/component/bedrock/StepsUpOnce.hpp"
#include "client/systems/player/component/bedrock/vehicle/WaveClock.hpp"
#include "util/Ecs.hpp"
#include "world/movement/PlayerPhysics.hpp"

namespace perlin::movement::vehicle {
    using namespace ecs;

    void floatHorses(Query<ReadWrite<physics::State>, ReadWrite<WaveClock>, Has<Horse>> horses,
                     Shared<Terrain> terrain, Change<StepsUpOnce> once);
}
