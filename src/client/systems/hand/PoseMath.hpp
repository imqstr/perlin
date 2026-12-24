#pragma once
#include <glm/glm.hpp>
#include <glm/gtc/matrix_transform.hpp>

namespace perlin::hand {
    constexpr float kPi = 3.14159265358979323846f;
    constexpr float kDeg = kPi / 180.0f;

    inline glm::mat4 T(float x, float y, float z) {
        return glm::translate(glm::mat4(1.0f), {x, y, z});
    }
    inline glm::mat4 Rx(float deg) {
        return glm::rotate(glm::mat4(1.0f), deg * kDeg, {1, 0, 0});
    }
    inline glm::mat4 Ry(float deg) {
        return glm::rotate(glm::mat4(1.0f), deg * kDeg, {0, 1, 0});
    }
    inline glm::mat4 Rz(float deg) {
        return glm::rotate(glm::mat4(1.0f), deg * kDeg, {0, 0, 1});
    }
    inline glm::mat4 S(float s) {
        return glm::scale(glm::mat4(1.0f), {s, s, s});
    }
    inline float Lerp(float t, float a, float b) {
        return a + (b - a) * t;
    }
    inline const glm::mat4 kMirrorX = glm::scale(glm::mat4(1.0f), glm::vec3(-1.0f, 1.0f, 1.0f));
}
