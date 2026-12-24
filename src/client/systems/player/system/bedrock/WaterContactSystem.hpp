#pragma once
#include "client/systems/player/component/shared/Terrain.hpp"
#include "client/systems/player/component/bedrock/TouchesWater.hpp"
#include "util/Ecs.hpp"
#include "world/movement/PlayerPhysics.hpp"

namespace perlin::movement {
    using namespace ecs;

    void senseWater(Query<Read<physics::State>> actors, Shared<Terrain> terrain,
                    Change<TouchesWater> touches);
}
