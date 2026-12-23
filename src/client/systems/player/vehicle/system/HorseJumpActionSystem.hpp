#pragma once
#include "client/systems/player/component/Terrain.hpp"
#include "client/systems/player/vehicle/component/HorseTraits.hpp"
#include "client/systems/player/vehicle/component/PendingJump.hpp"
#include "util/Ecs.hpp"
#include "world/movement/PlayerPhysics.hpp"

namespace perlin::movement::vehicle {
    using namespace ecs;

    void jumpHorses(
        Query<ReadWrite<physics::State>, Read<physics::Input>, Read<PendingJump>, Read<HorseTraits>> horses,
        Shared<Terrain> terrain, Change<PendingJump> jumps);
}
