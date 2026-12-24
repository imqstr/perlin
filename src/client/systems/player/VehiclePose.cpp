#include "client/systems/player/VehiclePose.hpp"

#include "client/systems/player/component/shared/SetFlag.hpp"
#include "client/systems/player/component/bedrock/vehicle/AngularVelocity.hpp"
#include "client/systems/player/component/bedrock/vehicle/OnGround.hpp"
#include "client/systems/player/component/bedrock/vehicle/Position.hpp"
#include "client/systems/player/component/bedrock/vehicle/Rotation.hpp"
#include "client/systems/player/component/bedrock/vehicle/Velocity.hpp"
#include "world/movement/PlayerPhysics.hpp"

#include <cmath>

namespace perlin::movement::vehicle {
    namespace {
        float squaredError(float server, double ours) {
            const float d = server - static_cast<float>(ours);
            return d * d;
        }
    }

    bool VehiclePose::agreesWith(const session::VehicleCorrection& server) const {
        constexpr float kTolerance = 1.0e-5f;
        const float positionError =
            squaredError(server.pos[2], position.z) +
            (squaredError(server.pos[1], position.y) + squaredError(server.pos[0], position.x));
        const float velocityError =
            squaredError(server.delta[2], velocity.z) +
            (squaredError(server.delta[1], velocity.y) + squaredError(server.delta[0], velocity.x));
        const float rotationError =
            squaredError(server.rotation[1], yaw) + squaredError(server.rotation[0], pitch);
        const bool turnsAlike = !server.angularVelocity || !angularVelocity ||
                                1.0e-4f >= std::fabs(*angularVelocity - *server.angularVelocity);
        return server.onGround == onGround && !(positionError > kTolerance) &&
               !(velocityError > kTolerance) && !(rotationError > kTolerance) && turnsAlike;
    }

    VehiclePose poseOf(const entt::registry& vehicles, entt::entity vehicle) {
        const auto [pitch, yaw] = vehicles.get<Rotation>(vehicle);
        if (const auto* body = vehicles.try_get<physics::State>(vehicle)) {
            return {{body->x, body->y, body->z},
                    {body->vx, body->vy, body->vz},
                    pitch,
                    yaw,
                    body->onGround,
                    std::nullopt};
        }
        const auto [position, velocity, turning] = vehicles.get<Position, Velocity, AngularVelocity>(vehicle);
        return {{position.x, position.y, position.z},
                {velocity.x, velocity.y, velocity.z},
                pitch,
                yaw,
                vehicles.all_of<OnGround>(vehicle),
                turning.value};
    }

    void place(entt::registry& vehicles, entt::entity vehicle, const session::VehicleCorrection& server) {
        const auto& [x, y, z] = server.pos;
        const auto& [vx, vy, vz] = server.delta;
        vehicles.get<Rotation>(vehicle) = {server.rotation[0], server.rotation[1]};
        if (auto* body = vehicles.try_get<physics::State>(vehicle)) {
            body->x = x;
            body->y = y;
            body->z = z;
            body->vx = vx;
            body->vy = vy;
            body->vz = vz;
            body->yaw = server.rotation[1];
            body->onGround = server.onGround;
            body->hasBox = false;
            return;
        }
        vehicles.get<Position>(vehicle) = {x, y, z};
        vehicles.get<Velocity>(vehicle) = {vx, vy, vz};
        auto& turning = vehicles.get<AngularVelocity>(vehicle);
        turning.value = server.angularVelocity.value_or(turning.value);
        setFlag<OnGround>(vehicles, vehicle, server.onGround);
    }
}
