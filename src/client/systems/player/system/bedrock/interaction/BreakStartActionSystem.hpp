#pragma once
#include "client/systems/player/component/bedrock/interaction/BreakClock.hpp"
#include "client/systems/player/component/bedrock/interaction/BreakingBlock.hpp"
#include "client/systems/player/component/bedrock/interaction/MiningSpeed.hpp"
#include "client/systems/player/component/bedrock/interaction/StartBreakRequest.hpp"
#include "util/Ecs.hpp"

namespace perlin::interaction {
    using namespace ecs;

    void applyBreakStart(Query<Read<StartBreakRequest>, Read<MiningSpeed>, ReadWrite<BreakClock>> starting,
                         Change<StartBreakRequest> requests, Change<BreakingBlock> breaking);
}
