#pragma once
#include "client/systems/player/component/bedrock/interaction/AimedBlock.hpp"
#include "client/systems/player/component/bedrock/interaction/AttackInput.hpp"
#include "client/systems/player/component/bedrock/interaction/BlockReplaced.hpp"
#include "client/systems/player/component/bedrock/interaction/BreakingBlock.hpp"
#include "client/systems/player/component/bedrock/interaction/StopBreakRequest.hpp"
#include "util/Ecs.hpp"

namespace perlin::interaction {
    using namespace ecs;

    void
    requestBreakStop(Query<Read<AttackInput>, Read<BreakingBlock>, Maybe<AimedBlock, BlockReplaced>> breakers,
                     Change<StopBreakRequest> requests);
}
