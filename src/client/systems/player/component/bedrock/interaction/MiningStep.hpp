#pragma once
#include "client/systems/player/component/bedrock/interaction/BreakingBlock.hpp"

namespace perlin::interaction {
    struct MiningStep {
        BreakingBlock target;
        bool finished = false;
    };
}
