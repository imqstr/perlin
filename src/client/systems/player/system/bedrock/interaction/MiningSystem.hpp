#pragma once
#include "client/systems/player/component/bedrock/interaction/BreakClock.hpp"
#include "client/systems/player/component/bedrock/interaction/BreakDelay.hpp"
#include "client/systems/player/component/bedrock/interaction/BreakingBlock.hpp"
#include "client/systems/player/component/bedrock/interaction/MiningSpeed.hpp"
#include "client/systems/player/component/bedrock/interaction/MiningStep.hpp"
#include "util/Ecs.hpp"

namespace perlin::interaction {
    using namespace ecs;

    void mineBlock(Query<ReadWrite<BreakingBlock>, Read<MiningSpeed>, ReadWrite<BreakClock>> miners,
                   Change<BreakingBlock> breaking, Change<BreakDelay> delays, Change<MiningStep> steps);
}
