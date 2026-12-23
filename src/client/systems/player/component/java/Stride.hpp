#pragma once
#include <glm/vec3.hpp>

namespace perlin::movement {
    // The move of one tick: where it started, what the speed asked for and what the blocks allowed.
    struct Stride {
        glm::dvec3 from{0.0}, wanted{0.0}, done{0.0};
    };
}
