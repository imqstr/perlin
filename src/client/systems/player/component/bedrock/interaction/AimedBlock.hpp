#pragma once
#include <glm/glm.hpp>

namespace perlin::interaction {
    struct AimedBlock {
        glm::ivec3 cell{};
        int face = 1;
    };
}
