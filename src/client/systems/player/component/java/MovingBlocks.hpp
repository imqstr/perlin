#pragma once
#include "world/movement/java/1.20.1/Pistons.hpp"

#include <vector>

namespace perlin::movement {
    struct MovingBlocks {
        std::vector<physics::java1201::MovingBlock> blocks;
    };
}
