#pragma once
#include "client/systems/player/component/shared/Crawling.hpp"
#include "client/systems/player/component/shared/Gliding.hpp"
#include "client/systems/player/component/bedrock/HeadInWater.hpp"
#include "client/systems/player/component/shared/Sneaking.hpp"
#include "client/systems/player/component/shared/Swimming.hpp"
#include "client/systems/player/component/shared/Terrain.hpp"
#include "util/Ecs.hpp"
#include "world/movement/PlayerPhysics.hpp"

namespace perlin::movement {
    using namespace ecs;

    void senseHeadInWater(Query<Read<physics::State>, Maybe<Crawling, Gliding, Sneaking, Swimming>> actors,
                          Shared<Terrain> terrain, Change<HeadInWater> headInWater);
}
