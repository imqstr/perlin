#pragma once
#include "client/systems/player/component/shared/Terrain.hpp"
#include "client/systems/player/component/bedrock/HorseTraits.hpp"
#include "client/systems/player/component/bedrock/PendingJump.hpp"
#include "client/systems/player/component/bedrock/TravelIntent.hpp"
#include "util/Ecs.hpp"
#include "world/movement/PlayerPhysics.hpp"

namespace perlin::movement::vehicle {
    using namespace ecs;

    void jumpHorses(
        Query<ReadWrite<physics::State>, Read<TravelIntent>, Read<PendingJump>, Read<HorseTraits>> horses,
        Shared<Terrain> terrain, Change<PendingJump> jumps);
}
