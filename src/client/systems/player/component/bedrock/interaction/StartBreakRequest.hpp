#pragma once
#include <cstdint>
#include <glm/glm.hpp>

namespace perlin::interaction {
    struct StartBreakRequest {
        glm::ivec3 cell{};
        int face = 1;
        uint16_t block = 0;
        bool startsAtZero = false;
    };
}
