#pragma once
#include "client/systems/multiplayer/session/VehicleCorrection.hpp"
#include "world/movement/VehiclePhysics.hpp"

#include <glm/vec3.hpp>
#include <optional>

namespace perlin::movement {
    struct VehiclePose {
        glm::dvec3 position, velocity;
        float pitch, yaw;
        bool onGround;
        std::optional<float> angularVelocity;

        bool agreesWith(const session::VehicleCorrection& server) const;
    };

    VehiclePose poseOf(const physics::vehicle::Boat& boat);
    VehiclePose poseOf(const physics::vehicle::Horse& horse);
    void place(physics::vehicle::Boat& boat, const session::VehicleCorrection& server);
    void place(physics::vehicle::Horse& horse, const session::VehicleCorrection& server);
}
