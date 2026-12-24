#pragma once
#include <cstdint>

namespace perlin::server {
    // How blocks look to actors, by block id: full blocks stop them, plants and the like do not.
    bool BlockSolid(uint16_t id);
    bool BlockLiquid(uint16_t id);
    bool FallsWithGravity(uint16_t id);
    // Whether a falling block falls on through this one.
    bool FallingFree(uint16_t id);
}
