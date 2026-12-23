#include "client/systems/player/VehiclePose.hpp"

#include <cmath>

namespace perlin::movement {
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

    VehiclePose poseOf(const physics::vehicle::Boat& boat) {
        return {{boat.x, boat.y, boat.z}, {boat.vx, boat.vy, boat.vz}, boat.pitch, boat.yaw, boat.onGround,
                boat.angularVelocity};
    }

    VehiclePose poseOf(const physics::vehicle::Horse& horse) {
        const auto& body = horse.state;
        return {{body.x, body.y, body.z},
                {body.vx, body.vy, body.vz},
                horse.pitch,
                horse.yaw,
                body.onGround,
                std::nullopt};
    }

    void place(physics::vehicle::Boat& boat, const session::VehicleCorrection& server) {
        boat.x = server.pos[0];
        boat.y = server.pos[1];
        boat.z = server.pos[2];
        boat.vx = server.delta[0];
        boat.vy = server.delta[1];
        boat.vz = server.delta[2];
        boat.pitch = server.rotation[0];
        boat.yaw = server.rotation[1];
        boat.angularVelocity = server.angularVelocity.value_or(boat.angularVelocity);
        boat.onGround = server.onGround;
    }

    void place(physics::vehicle::Horse& horse, const session::VehicleCorrection& server) {
        auto& body = horse.state;
        body.x = server.pos[0];
        body.y = server.pos[1];
        body.z = server.pos[2];
        body.vx = server.delta[0];
        body.vy = server.delta[1];
        body.vz = server.delta[2];
        horse.pitch = server.rotation[0];
        horse.yaw = body.yaw = server.rotation[1];
        body.onGround = server.onGround;
        body.hasBox = false;
    }
}
