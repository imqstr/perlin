#pragma once
#include "client/systems/player/component/shared/SneakInput.hpp"
#include "client/systems/player/component/shared/Sneaking.hpp"
#include "client/systems/player/component/shared/Terrain.hpp"
#include "util/Ecs.hpp"
#include "world/movement/PlayerPhysics.hpp"

namespace perlin::movement {
    using namespace ecs;

    void senseScaffolding(
        Query<Read<physics::State>, Read<SneakInput>, ReadWrite<physics::Input>, Maybe<Sneaking>> actors,
        Shared<Terrain> terrain);
}
