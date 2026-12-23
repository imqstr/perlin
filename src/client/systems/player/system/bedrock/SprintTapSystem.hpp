#pragma once
#include "client/systems/player/component/bedrock/ItemUseSlowdown.hpp"
#include "client/systems/player/component/shared/SprintTap.hpp"
#include "util/Ecs.hpp"

namespace perlin::movement {
    using namespace ecs;

    void ageSprintTaps(Query<ReadWrite<SprintTap>, Maybe<ItemUseSlowdown>> tapping, Change<SprintTap> taps);
}
