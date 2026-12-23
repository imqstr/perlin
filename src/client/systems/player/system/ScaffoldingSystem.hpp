#pragma once
#include "client/systems/player/component/SneakInput.hpp"
#include "client/systems/player/component/Sneaking.hpp"
#include "client/systems/player/component/Terrain.hpp"
#include "util/Ecs.hpp"
#include "world/movement/PlayerPhysics.hpp"

namespace perlin::movement {
    using namespace ecs;

    void senseScaffolding(
        Query<Read<physics::State>, Read<SneakInput>, ReadWrite<physics::Input>, Maybe<Sneaking>> actors,
        Shared<Terrain> terrain);
}
