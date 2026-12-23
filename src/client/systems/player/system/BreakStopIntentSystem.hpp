#pragma once
#include "client/systems/player/component/AimedBlock.hpp"
#include "client/systems/player/component/AttackInput.hpp"
#include "client/systems/player/component/BlockReplaced.hpp"
#include "client/systems/player/component/BreakingBlock.hpp"
#include "client/systems/player/component/StopBreakRequest.hpp"
#include "util/Ecs.hpp"

namespace perlin::interaction {
    using namespace ecs;

    void
    requestBreakStop(Query<Read<AttackInput>, Read<BreakingBlock>, Maybe<AimedBlock, BlockReplaced>> breakers,
                     Change<StopBreakRequest> requests);
}
