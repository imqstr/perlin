#include "client/systems/player/system/bedrock/vehicle/BoatControlSystem.hpp"

#include <cmath>

namespace perlin::movement::vehicle {
    namespace {
        constexpr int32_t kSteerableTicks = 24;

        float strokeOf(BoatPaddles::Paddle& paddle) {
            const float stroke = paddle.force * 0.01375f;
            if (stroke == 0.0f) {
                paddle.strokeStart = -1;
                return 0.0f;
            }
            return stroke;
        }
    }

    void steerBoats(Query<ReadWrite<BoatPaddles>, ReadWrite<Velocity>, ReadWrite<AngularVelocity>,
                          ReadWrite<Rotation>, Read<BoatGrip>, Read<Submersion>>
                        boats) {
        for (const auto [boat, paddles, velocity, turning, rotation, grip, submersion] : boats.each()) {
            if (submersion.ticks > kSteerableTicks) {
                continue;
            }
            const float left = strokeOf(paddles.left);
            const float right = strokeOf(paddles.right);
            // The game also has a sideways push, which is always zero.
            constexpr float side = 0.0f;
            float forward = 0.0f, turn = 0.0f;
            if (grip.canRow) {
                forward = left + right;
                turn = 3.0f * left + -3.0f * right;
            }
            const float speedSquared = velocity.z * velocity.z + velocity.x * velocity.x;
            if (0.010000001f > speedSquared && turn != 0.0f) {
                forward = forward * grip.friction;
                turn = turn * 1.6f;
            }
            turning.value = (turn * 10.0f + turning.value) * grip.friction;
            rotation.yaw = turning.value + rotation.yaw;

            const float angle = (90.0f - rotation.yaw) * 0.017453292f;
            const float cosine = std::cos(angle);
            const float sine = std::sin(angle);
            const float pushX = forward * sine + side * cosine;
            const float pushZ = forward * cosine - sine * side;
            velocity.x = (pushX + velocity.x) * grip.friction;
            velocity.y = side + velocity.y;
            velocity.z = (pushZ + velocity.z) * grip.friction;
        }
    }
}
