#pragma once
#include "client/systems/player/component/Crawling.hpp"
#include "client/systems/player/component/Gliding.hpp"
#include "client/systems/player/component/HeadInWater.hpp"
#include "client/systems/player/component/Sneaking.hpp"
#include "client/systems/player/component/Swimming.hpp"
#include "client/systems/player/component/Terrain.hpp"
#include "util/Ecs.hpp"
#include "world/movement/PlayerPhysics.hpp"

namespace perlin::movement {
    using namespace ecs;

    void senseHeadInWater(Query<Read<physics::State>, Maybe<Crawling, Gliding, Sneaking, Swimming>> actors,
                          Shared<Terrain> terrain, Change<HeadInWater> headInWater);
}
