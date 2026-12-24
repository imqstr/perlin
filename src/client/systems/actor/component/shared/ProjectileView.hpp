#pragma once
#include <glm/glm.hpp>

namespace perlin::entity {
    struct ProjectileView {
        bool projBlocked = false, projGrounded = false, arrowStopped = false, flightKnown = false;
        glm::vec2 flightAngles{0.0f}, prevFlightAngles{0.0f};
        int arrowShakeTicks = 0;
    };
}
