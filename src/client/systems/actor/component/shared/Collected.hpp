#pragma once
#include <cstdint>
#include <glm/glm.hpp>

namespace perlin::entity {
    struct Collected {
        uint64_t collector;
        double startMs;
        glm::dvec3 from;
    };
}
