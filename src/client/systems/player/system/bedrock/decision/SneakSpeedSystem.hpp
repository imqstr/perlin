#pragma once
#include "client/systems/player/component/bedrock/SneakSpeed.hpp"
#include "client/systems/player/component/shared/Sneaking.hpp"
#include "util/Ecs.hpp"

namespace perlin::movement {
    using namespace ecs;

    void updateSneakSpeed(Query<ReadWrite<SneakSpeed>, Maybe<Sneaking>> actors);
}
