#pragma once
#include "client/systems/player/component/SneakSpeed.hpp"
#include "client/systems/player/component/Sneaking.hpp"
#include "util/Ecs.hpp"

namespace perlin::movement {
    using namespace ecs;

    void updateSneakSpeed(Query<ReadWrite<SneakSpeed>, Maybe<Sneaking>> actors);
}
