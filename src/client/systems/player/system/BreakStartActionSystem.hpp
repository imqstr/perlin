#pragma once
#include "client/systems/player/component/BreakClock.hpp"
#include "client/systems/player/component/BreakingBlock.hpp"
#include "client/systems/player/component/MiningSpeed.hpp"
#include "client/systems/player/component/StartBreakRequest.hpp"
#include "util/Ecs.hpp"

namespace perlin::interaction {
    using namespace ecs;

    void applyBreakStart(Query<Read<StartBreakRequest>, Read<MiningSpeed>, ReadWrite<BreakClock>> starting,
                         Change<StartBreakRequest> requests, Change<BreakingBlock> breaking);
}
