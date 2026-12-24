#pragma once
#include <array>
#include <glm/vec3.hpp>

namespace perlin::movement {
    // Where the player steered the vehicle in this tick.
    struct VehicleMove {
        glm::dvec3 position{0.0}, velocity{0.0};
        float yaw = 0, pitch = 0;
        bool onGround = false;
        std::array<bool, 2> paddles{};
    };
}
