#pragma once
#include "client/systems/player/component/AimedBlock.hpp"
#include "client/systems/player/component/AttackInput.hpp"
#include "client/systems/player/component/BreakDelay.hpp"
#include "client/systems/player/component/BreakingBlock.hpp"
#include "client/systems/player/component/StartBreakRequest.hpp"
#include "util/Ecs.hpp"

namespace perlin::interaction {
    using namespace ecs;

    void
    requestBreakStart(Query<Read<AttackInput>, Read<AimedBlock>, Without<BreakingBlock, BreakDelay>> ready,
                      Change<StartBreakRequest> requests);
}
