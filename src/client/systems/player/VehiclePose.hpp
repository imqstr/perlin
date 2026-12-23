#pragma once
#include "client/systems/multiplayer/session/VehicleCorrection.hpp"

#include <entt/entity/registry.hpp>
#include <glm/vec3.hpp>
#include <optional>

namespace perlin::movement::vehicle {
    struct VehiclePose {
        glm::dvec3 position, velocity;
        float pitch, yaw;
        bool onGround;
        std::optional<float> angularVelocity;

        bool agreesWith(const session::VehicleCorrection& server) const;
    };

    VehiclePose poseOf(const entt::registry& vehicles, entt::entity vehicle);
    void place(entt::registry& vehicles, entt::entity vehicle, const session::VehicleCorrection& server);
}
