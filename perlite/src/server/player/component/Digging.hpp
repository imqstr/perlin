#pragma once
#include "world/level/BlockPos.hpp"

namespace perlin::server::player {
    struct Digging {
        BlockPos at;
        uint16_t block = 0;
        int face = 1;
        double speed = 0; // how much of the block goes each tick
        int punches = 0;
    };
}
