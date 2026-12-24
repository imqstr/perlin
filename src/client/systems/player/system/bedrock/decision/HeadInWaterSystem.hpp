#pragma once
#include "client/systems/player/component/bedrock/BreathBlock.hpp"
#include "client/systems/player/EyeLevel.hpp"
#include "client/systems/player/component/bedrock/HeadInWater.hpp"
#include "client/systems/player/component/shared/Terrain.hpp"
#include "util/Ecs.hpp"
#include "world/movement/PlayerPhysics.hpp"

namespace perlin::movement {
    using namespace ecs;

    void senseHeadInWater(Query<Read<physics::State>, Read<EyeLevel>> actors, Shared<Terrain> terrain,
                          Change<HeadInWater> headInWater, Change<BreathBlock> breath);
}
