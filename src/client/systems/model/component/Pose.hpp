#pragma once
#include <glm/glm.hpp>

namespace perlin::entity {
    struct Pose {
        glm::dvec3 pos{0.0};
        float pitch = 0, yaw = 0, headYaw = 0;
    };
}
