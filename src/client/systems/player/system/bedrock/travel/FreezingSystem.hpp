#pragma once
#include "client/systems/player/component/bedrock/FreezeImmune.hpp"
#include "client/systems/player/component/bedrock/Freezing.hpp"
#include "client/systems/player/component/shared/Terrain.hpp"
#include "util/Ecs.hpp"
#include "world/movement/PlayerPhysics.hpp"

namespace perlin::movement {
    using namespace ecs;

    void freezeInPowderSnow(Query<Read<physics::State>, ReadWrite<Freezing>, Maybe<FreezeImmune>> actors,
                            Shared<Terrain> terrain);
}
