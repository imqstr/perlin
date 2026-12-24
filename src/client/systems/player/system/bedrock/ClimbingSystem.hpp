#pragma once
#include "client/systems/player/component/bedrock/Climbing.hpp"
#include "client/systems/player/component/shared/Terrain.hpp"
#include "util/Ecs.hpp"
#include "world/movement/PlayerPhysics.hpp"

namespace perlin::movement {
    using namespace ecs;

    void senseClimbing(Query<Read<physics::State>, Read<physics::Input>> actors, Shared<Terrain> terrain,
                       Change<Climbing> climbing);
}
