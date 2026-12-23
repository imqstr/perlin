#pragma once
#include "client/systems/player/component/OpenAbove.hpp"
#include "client/systems/player/component/Sneaking.hpp"
#include "client/systems/player/component/Terrain.hpp"
#include "util/Ecs.hpp"
#include "world/movement/PlayerPhysics.hpp"

namespace perlin::movement {
    using namespace ecs;

    void senseOpenAbove(Query<Read<physics::State>, Maybe<Sneaking>> actors, Shared<Terrain> terrain,
                        Change<OpenAbove> openAbove);
}
