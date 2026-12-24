#pragma once
#include "client/systems/player/component/bedrock/interaction/BreakClock.hpp"
#include "client/systems/player/component/bedrock/interaction/BreakDelay.hpp"
#include "client/systems/player/component/bedrock/interaction/BreakingBlock.hpp"
#include "client/systems/player/component/bedrock/interaction/StopBreakRequest.hpp"
#include "util/Ecs.hpp"

namespace perlin::interaction {
    using namespace ecs;

    void applyBreakStop(Query<Read<StopBreakRequest>, ReadWrite<BreakClock>> stopping,
                        Change<StopBreakRequest> requests, Change<BreakingBlock> breaking,
                        Change<BreakDelay> delays);
}
