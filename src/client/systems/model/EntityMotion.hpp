#pragma once
#include "client/systems/model/EntityTracker.hpp"

namespace perlin::entity::motion {
    float SignedPitch(float degrees);
    glm::dvec3 BedrockPlayerSeat(glm::dvec3 vehiclePos, float vehicleYaw, const std::array<float, 3>& offset);
}
