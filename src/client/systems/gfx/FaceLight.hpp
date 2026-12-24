#pragma once
#include <algorithm>
#include <cstdint>
#include <glm/glm.hpp>

namespace perlin {
    // How the direction of a face changes the light of a model. The skinning program has the same formulas.
    enum class FaceShading : uint8_t { None, Java, Bedrock };

    // An overlay also lights the model up, by this much at full strength.
    inline constexpr float kOverlayLight = 0.35f;

    inline float FaceLight(FaceShading shading, const glm::vec3& normal) {
        switch (shading) {
        case FaceShading::Java: {
            static const glm::vec3 l0 = glm::normalize(glm::vec3(0.2f, 1.0f, -0.7f));
            static const glm::vec3 l1 = glm::normalize(glm::vec3(-0.2f, 1.0f, 0.7f));
            const float lit = std::max(0.0f, glm::dot(normal, l0)) + std::max(0.0f, glm::dot(normal, l1));
            return std::min(1.0f, lit * 0.6f + 0.4f);
        }
        case FaceShading::Bedrock:
            return 0.45f + 0.275f * (1.0f + normal.y) - 0.1f * normal.x * normal.x +
                   0.1f * normal.z * normal.z;
        case FaceShading::None:
            break;
        }
        return 1.0f;
    }
}
