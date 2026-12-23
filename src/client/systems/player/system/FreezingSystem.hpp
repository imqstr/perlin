#pragma once
#include "client/systems/player/component/FreezeImmune.hpp"
#include "client/systems/player/component/Freezing.hpp"
#include "client/systems/player/component/Terrain.hpp"
#include "util/Ecs.hpp"
#include "world/movement/PlayerPhysics.hpp"

namespace perlin::movement {
    using namespace ecs;

    void freezeInPowderSnow(Query<Read<physics::State>, ReadWrite<Freezing>, Maybe<FreezeImmune>> actors,
                            Shared<Terrain> terrain);
}
