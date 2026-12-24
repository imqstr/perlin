#pragma once
#include "client/systems/attachable/Geometry.hpp"
#include "util/Angles.hpp"
#include <algorithm>
#include <cmath>
#include <string_view>

namespace perlin::entity::java {
    inline float Turn(float a, float b, float t) {
        return a + math::WrapDegrees(b - a) * t;
    }
    // How far a corpse has tipped over, from 0 to 1.
    inline float Fallen(float seconds) {
        return std::min(1.0f, std::sqrt(std::max(0.0f, (seconds * 20.0f - 1.0f) / 20.0f * 1.6f)));
    }

    inline float PlayerBodyPitch(bool sleeping, float glideTime, float pitch) {
        const float glideProgress = std::clamp(glideTime * 2.0f, 0.0f, 1.0f);
        return (sleeping ? -90.0f : 0.0f) - glideProgress * glideProgress * (90.0f + pitch);
    }

    struct BodyRotation {
        float previous = 0, current = 0;
        void Reset(float yaw) {
            previous = current = yaw;
        }
        void PlayerTick(double dx, double dz, float facing, bool swinging) {
            previous = current;
            float target = current;
            if (dx * dx + dz * dz > 0.0025000002) {
                float direction = static_cast<float>(std::atan2(dz, dx) * 57.295779513 - 90.0);
                const float difference = std::abs(math::WrapDegrees(facing - direction));
                target = difference > 95.0f ? direction - 180.0f : direction;
            }
            if (swinging)
                target = facing;
            current = Turn(current, target, 0.3f);
            const float difference = math::WrapDegrees(facing - current);
            current += difference - std::clamp(difference, -50.0f, 50.0f);
            previous = current - math::WrapDegrees(current - previous);
        }
        void ClassicPlayerTick(double dx, double dz, float facing, bool swinging) {
            previous = current;
            float target = current;
            if (dx * dx + dz * dz > 0.0025000002) {
                const float direction = static_cast<float>(std::atan2(dz, dx) * 180.0 / 3.1415927 - 90.0);
                target =
                    std::abs(math::WrapDegrees(facing - direction)) > 95.0f ? direction - 180.0f : direction;
            }
            if (swinging)
                target = facing;
            current += math::WrapDegrees(target - current) * 0.3f;
            const float difference = std::clamp(math::WrapDegrees(facing - current), -75.0f, 75.0f);
            current = facing - difference;
            if (difference * difference > 2500.0f)
                current += difference * 0.2f;
            previous = current - math::WrapDegrees(current - previous);
        }
        float Sample(float partial) const {
            return Turn(previous, current, partial);
        }
    };

    // The head turns in ticks and is drawn between the last two.
    struct HeadTicks {
        float previous = 0, current = 0;
        double clock = 0;

        float Advance(float yaw, float dt) {
            clock += dt;
            for (int guard = 0; clock >= 0.05 && guard < 8; ++guard) {
                clock -= 0.05;
                previous = current;
                current = yaw;
            }
            clock = std::min(clock, 0.05);
            return previous + math::WrapDegrees(current - previous) * static_cast<float>(clock / 0.05);
        }
    };

    // How far the body turns after the head, and how far it may stay behind.
    struct BodyModel {
        void (BodyRotation::*tick)(double dx, double dz, float facing, bool swinging);
        float limit;
    };
    inline constexpr BodyModel kPlayerBody{&BodyRotation::PlayerTick, 50.0f};
    inline constexpr BodyModel kClassicPlayerBody{&BodyRotation::ClassicPlayerTick, 75.0f};

    struct PlayerBodyClock {
        BodyRotation rotation;
        double remainder = 0, lastX = 0, lastZ = 0, tickX = 0, tickZ = 0;
        float lastHead = 0;
        bool init = false;
        void Reset(double x, double z, float head) {
            rotation.Reset(head);
            remainder = 0;
            lastX = tickX = x;
            lastZ = tickZ = z;
            lastHead = head;
            init = true;
        }
        float Frame(const BodyModel& model, double x, double z, float head, double dt, bool swinging,
                    bool riding, float facing) {
            if (!init || (x - lastX) * (x - lastX) + (z - lastZ) * (z - lastZ) > 64.0)
                Reset(x, z, head);
            remainder += dt;
            int ticks = 0;
            while (remainder + 1e-10 >= 0.05 && ticks < 8) {
                remainder = std::max(0.0, remainder - 0.05);
                const double f = dt > 0 ? std::clamp(1.0 - remainder / dt, 0.0, 1.0) : 1.0;
                const double tx = lastX + (x - lastX) * f, tz = lastZ + (z - lastZ) * f;
                if (riding) {
                    rotation.previous = rotation.current;
                    rotation.current = Turn(rotation.current, facing, 0.3f);
                } else
                    (rotation.*model.tick)(tx - tickX, tz - tickZ,
                                           Turn(lastHead, head, static_cast<float>(f)), swinging);
                tickX = tx;
                tickZ = tz;
                ++ticks;
            }

            remainder = std::min(remainder, 0.05);
            lastX = x;
            lastZ = z;
            lastHead = head;
            const float body = rotation.Sample(static_cast<float>(remainder / 0.05));
            if (!riding)

                return body;

            const float headDiff = std::clamp(math::WrapDegrees(head - body), -85.0f, 85.0f);
            float riderBody = head - headDiff;
            if (std::abs(headDiff) > 50.0f)
                riderBody += headDiff * 0.2f;
            return riderBody;
        }
    };
    struct Part {
        glm::vec3 rotation{0}, offset{0};
    };
    struct PlayerPose {
        Part head, body, rightArm, leftArm, rightLeg, leftLeg;
    };
    enum class ArmPose {
        Empty,
        Item,
        Block,
        Bow,
        Trident,
        CrossbowCharge,
        CrossbowHold,
        Spyglass,
        Horn,
        Brush,
        Spear
    };
    struct PlayerState {
        float headYaw = 0, pitch = 0, walk = 0, speed = 0, age = 0, attack = 0, swim = 0, speedScale = 1;
        float useTicks = 0, chargeTicks = 25;
        bool crouching = false, riding = false, gliding = false, usingItem = false;
        bool useLeft = false, mainLeft = false, attackLeft = false, swinging = false;
        bool spearAttack = false;
        std::string_view spearItem = "minecraft:iron_spear";
        ArmPose right = ArmPose::Empty, left = ArmPose::Empty;
    };
    PlayerPose AnimatePlayer(const PlayerState& state);
    PlayerPose AnimatePlayerClassic(const PlayerState& state);
    bool ApplyPlayerPose(const PlayerPose& player, const attachable::Geometry* geometry,
                         attachable::Pose& pose);
}
