#pragma once
#include "client/systems/player/component/BreakClock.hpp"
#include "client/systems/player/component/BreakDelay.hpp"
#include "client/systems/player/component/BreakingBlock.hpp"
#include "client/systems/player/component/StopBreakRequest.hpp"
#include "util/Ecs.hpp"

namespace perlin::interaction {
    using namespace ecs;

    void applyBreakStop(Query<Read<StopBreakRequest>, ReadWrite<BreakClock>> stopping,
                        Change<StopBreakRequest> requests, Change<BreakingBlock> breaking,
                        Change<BreakDelay> delays);
}
