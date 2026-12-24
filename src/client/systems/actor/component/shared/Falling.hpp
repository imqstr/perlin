#pragma once
#include <glm/glm.hpp>

namespace perlin::entity {
    struct Falling {
        bool tnt = false, gravityFirst = false;
        bool heardFromServer = false, serverGrounded = false, motionFresh = false;
        glm::dvec3 correction{0.0}, lastServer{0.0};
        int ticksSinceServer = 0;
    };
}
