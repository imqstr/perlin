#pragma once

#include "world/level/levelgen/bedrock/BlockTraits.hpp"

namespace perlin::server::rail {
    std::optional<bedrock::IVec3> SlopeSupport(uint16_t block);
}
