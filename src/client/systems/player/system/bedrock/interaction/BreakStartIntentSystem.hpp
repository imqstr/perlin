#pragma once
#include "client/systems/player/component/bedrock/interaction/AimedBlock.hpp"
#include "client/systems/player/component/bedrock/interaction/AttackInput.hpp"
#include "client/systems/player/component/bedrock/interaction/BreakDelay.hpp"
#include "client/systems/player/component/bedrock/interaction/BreakingBlock.hpp"
#include "client/systems/player/component/bedrock/interaction/StartBreakRequest.hpp"
#include "util/Ecs.hpp"

namespace perlin::interaction {
    using namespace ecs;

    void
    requestBreakStart(Query<Read<AttackInput>, Read<AimedBlock>, Without<BreakingBlock, BreakDelay>> ready,
                      Change<StartBreakRequest> requests);
}
