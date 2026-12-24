#pragma once
#include <glm/vec3.hpp>

namespace perlin::movement {
    struct Passenger {
        glm::dvec3 seat{0.0};
        // Without a seat from the server the eyes sit at a default height.
        bool seatKnown = false;
    };
}
