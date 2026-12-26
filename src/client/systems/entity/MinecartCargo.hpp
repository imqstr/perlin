#pragma once

#include <glm/ext/matrix_transform.hpp>
#include <glm/glm.hpp>

namespace perlin::entity {
    // Where the block cell of a carried block lies in the model of a minecart, whose unit is a sixteenth of a
    // block and whose Z axis is mirrored. Java Edition draws the block at three quarters of its size.
    inline glm::mat4 CargoCell(int height) {
        constexpr float kSize = 12.0f, kCartOrigin = 6.0f;
        const float bottom = kCartOrigin + (static_cast<float>(height) - 8.0f) * kSize / 16.0f;
        glm::mat4 cell = glm::translate(glm::mat4(1.0f), glm::vec3(0.0f, bottom, 0.0f));
        cell = glm::scale(cell, glm::vec3(kSize, kSize, -kSize));
        cell = glm::rotate(cell, glm::radians(90.0f), glm::vec3(0.0f, 1.0f, 0.0f));
        return glm::translate(cell, glm::vec3(-0.5f, 0.0f, -0.5f));
    }
}
