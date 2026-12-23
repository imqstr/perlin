#pragma once
#include "client/systems/player/component/BreakingBlock.hpp"

namespace perlin::interaction {
    struct MiningStep {
        BreakingBlock target;
        bool finished = false;
    };
}
