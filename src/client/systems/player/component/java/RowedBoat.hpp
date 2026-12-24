#pragma once
#include "world/movement/java/1.12.2/Boat.hpp"

#include <cstdint>
#include <glm/vec3.hpp>

namespace perlin::movement {
    // The boat that the player rows, ahead of the server.
    struct RowedBoat {
        uint64_t runtime = 0, spawn = 0;
        uint32_t corrections = 0;
        glm::dvec3 position{0.0}, velocity{0.0};
        float yaw = 0, pitch = 0, turn = 0;
        // The vertical speed before the blocks stopped it.
        double fallSpeed = 0;
        physics::java1122::BoatMedium medium = physics::java1122::BoatMedium::Unknown;
        bool onGround = false;

        physics::Box hull() const {
            return physics::java1122::BoatHull(position.x, position.y, position.z);
        }
    };
}
