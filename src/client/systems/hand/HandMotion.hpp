#pragma once
#include "client/systems/hand/PoseMath.hpp"

#include <algorithm>
#include <cmath>

namespace perlin::hand {
    // The Bedrock hand trails the turning camera on a damped spring.
    class TurnSway {
    public:
        // `look` is pitch and yaw in degrees.
        void turn(glm::vec2 look, float seconds) {
            if (!seen) {
                seen = true;
                lastLook = look;
            }
            if (!(seconds > 0.0f)) {
                return;
            }
            seconds = std::min(seconds, 0.2f);
            glm::vec2 turned = look - lastLook;
            turned.y = std::remainder(turned.y, 360.0f);
            lastLook = look;
            speed =
                glm::clamp(glm::mix(turned / seconds, speed, std::pow(0.8f, seconds * 60.0f)), -50.0f, 50.0f);
            while (seconds > 0.0f) {
                const float step = std::min(seconds, 1.0f / 120.0f);
                seconds -= step;
                velocity += (90.0f * speed - 900.0f * offset - 42.0f * velocity) * step;
                offset += velocity * step;
            }
        }
        glm::mat4 view() const {
            return Rx(offset.x) * Ry(offset.y);
        }

    private:
        bool seen = false;
        glm::vec2 lastLook{0.0f}, speed{0.0f}, offset{0.0f}, velocity{0.0f};
    };

    // How far the steps move the Bedrock arm.
    class StepStrength {
    public:
        // `walkSpeed` is in blocks per tick, 0 off the ground.
        void follow(float walkSpeed, float seconds) {
            if (seconds > 0.0f) {
                strength = std::lerp(std::min(walkSpeed, 0.1f), strength, std::pow(0.98f, seconds * 60.0f));
            }
        }
        float value() const {
            return strength;
        }

    private:
        float strength = 0.0f;
    };
}
