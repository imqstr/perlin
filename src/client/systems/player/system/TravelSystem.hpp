#pragma once
#include "client/systems/player/component/JumpStarted.hpp"
#include "client/systems/player/component/Simulated.hpp"
#include "client/systems/player/component/Terrain.hpp"
#include "util/Ecs.hpp"
#include "world/movement/PlayerPhysics.hpp"

namespace perlin::movement {
    using namespace ecs;

    void
    travel(Query<ReadWrite<physics::State>, Read<physics::Input>, Read<physics::Attributes>, Has<Simulated>>
               actors,
           Shared<Terrain> terrain, Change<JumpStarted> jumps);
    void waitForTerrain(Query<ReadWrite<physics::State>, Without<Simulated>> actors);
}
