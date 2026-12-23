#pragma once
#include "client/systems/player/component/Headroom.hpp"
#include "client/systems/player/component/Terrain.hpp"
#include "util/Ecs.hpp"
#include "world/movement/PlayerPhysics.hpp"

namespace perlin::movement {
    using namespace ecs;

    void senseHeadroom(Query<Read<physics::State>> actors, Shared<Terrain> terrain,
                       Change<Headroom> headroom);
}
