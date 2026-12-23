#pragma once
#include "client/systems/player/component/BreakClock.hpp"
#include "client/systems/player/component/BreakDelay.hpp"
#include "client/systems/player/component/BreakingBlock.hpp"
#include "client/systems/player/component/MiningSpeed.hpp"
#include "client/systems/player/component/MiningStep.hpp"
#include "util/Ecs.hpp"

namespace perlin::interaction {
    using namespace ecs;

    void mineBlock(Query<ReadWrite<BreakingBlock>, Read<MiningSpeed>, ReadWrite<BreakClock>> miners,
                   Change<BreakingBlock> breaking, Change<BreakDelay> delays, Change<MiningStep> steps);
}
