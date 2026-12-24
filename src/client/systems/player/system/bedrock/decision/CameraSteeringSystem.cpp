#include "client/systems/player/system/bedrock/decision/CameraSteeringSystem.hpp"
#include "world/movement/SineTable.hpp"

#include <cmath>
#include <glm/trigonometric.hpp>
#include <limits>

namespace perlin::movement {
    namespace {
        void faceMovement(const CameraSteering& camera, Look& look, physics::MoveVector& move, float length) {
            const float yaw = glm::radians(camera.yaw);
            const float x = move.forward * std::cos(yaw) - move.strafe * std::sin(yaw);
            const float z = move.forward * std::sin(yaw) + move.strafe * std::cos(yaw);
            look = {.yaw = glm::degrees(std::atan2(z, x)), .pitch = 0.0f};
            move = {.forward = length, .strafe = 0.0f};
        }

        void strafeAlongCamera(const CameraSteering& camera, const Look& look, physics::MoveVector& move) {
            namespace bds = physics::bds;
            const float angle =
                bds::detail::Round(bds::detail::Round((camera.yaw - look.yaw) * 0.017453292f) * 10430.378f);
            const float sine = bds::CurrentSineEntry(bds::SineIndex(angle));
            const float cosine = bds::CurrentSineEntry(bds::SineIndex(bds::detail::Round(angle + 16384.0f)));
            move = {.forward = move.forward * cosine - move.strafe * sine,
                    .strafe = move.strafe * cosine + move.forward * sine};
        }

        void turnByStrafing(Look& look, physics::MoveVector& move, float length) {
            if (length <= 0.1f) {
                move = {};
                return;
            }
            look.pitch = 0.0f;
            const float fromForward = 1.0f - move.forward;
            const float turn = move.forward < 0.0f ? 2.0f - fromForward : fromForward;
            if (turn > 0.23f) {
                const float shifted = turn - 1.0f;
                const float amount = (1.0f + shifted * shifted * shifted) * 10.0f;
                look.yaw += move.strafe > 0.0f ? amount : -amount;
            }
            if (turn > 0.66f) {
                move = {};
            }
        }
    }

    void steerByCamera(
        Query<Read<CameraSteering>, ReadWrite<Look>, ReadWrite<physics::MoveVector>, Without<Passenger>>
            actors) {
        for (const auto [actor, camera, look, move] : actors.each()) {
            const float length = std::sqrt(move.forward * move.forward + move.strafe * move.strafe);
            if (length <= std::numeric_limits<float>::epsilon()) {
                continue;
            }
            switch (camera.scheme) {
            case CameraSteering::Scheme::CameraRelative:
                faceMovement(camera, look, move, length);
                break;
            case CameraSteering::Scheme::CameraRelativeStrafe:
                look.pitch = 0.0f;
                strafeAlongCamera(camera, look, move);
                break;
            case CameraSteering::Scheme::PlayerRelative:
                turnByStrafing(look, move, length);
                break;
            default:
                break;
            }
        }
    }
}
