#pragma once
#include "client/systems/player/component/Look.hpp"
#include "client/systems/player/component/LookHeight.hpp"
#include "util/Ecs.hpp"
#include "world/movement/PlayerPhysics.hpp"

namespace perlin::movement {
    using namespace ecs;

    void measureLookHeight(Query<Read<physics::State>, Read<Look>, ReadWrite<LookHeight>> actors);
}
