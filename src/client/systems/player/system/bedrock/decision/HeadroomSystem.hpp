#pragma once
#include "client/systems/player/component/bedrock/Headroom.hpp"
#include "client/systems/player/component/shared/Terrain.hpp"
#include "util/Ecs.hpp"
#include "world/movement/PlayerPhysics.hpp"

namespace perlin::movement {
    using namespace ecs;

    void senseHeadroom(Query<Read<physics::State>> actors, Shared<Terrain> terrain,
                       Change<Headroom> headroom);
}
