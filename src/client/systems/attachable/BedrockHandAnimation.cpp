#include "client/systems/attachable/BedrockHandAnimation.hpp"
#include "client/systems/attachable/Geometry.hpp"
#include "client/systems/actor/EntityScale.hpp"
#include "client/systems/actor/EntityTracker.hpp"
#include "world/movement/SineTable.hpp"
#include <glm/gtc/matrix_transform.hpp>
#include <algorithm>
#include <cmath>
#include <numbers>

namespace perlin::entity::bedrock {
    namespace {
        constexpr float pi = std::numbers::pi_v<float>;

        float Phase(float t, float begin, float end) {
            return std::clamp((t - begin) / (end - begin), 0.0f, 1.0f);
        }

        float EaseInOutExpo(float t) {
            if (t <= 0.0f || t >= 1.0f)
                return t;
            return t < 0.5f ? std::exp2(20 * t - 10) / 2 : 1 - std::exp2(10 - 20 * t) / 2;
        }

        float EaseInOutElastic(float t) {
            if (t <= 0.0f || t >= 1.0f)
                return t;
            const float wave = std::sin((20 * t - 10.75f) * (2 * pi / 3));
            return t < 0.5f ? -std::exp2(20 * t - 10) * wave / 2 : 1 + std::exp2(10 - 20 * t) * wave / 2;
        }

        float EaseInOutBack(float t) {
            constexpr float overshoot = 1.70158f * 1.525f;
            if (t < 0.5f) {
                const float x = 2 * t;
                return x * x * ((overshoot + 1) * x - overshoot) / 2;
            }
            const float x = 2 * t - 2;
            return 1 + x * x * ((overshoot + 1) * x + overshoot) / 2;
        }

        glm::mat4 FirstPersonShoulder(float attack, float equip, bool left, bool slim) {
            const auto arm = FirstPersonArm(attack, equip);
            const glm::vec3 shoulder(-5, slim ? 21.5f : 22.0f, 0);
            const glm::mat4 eye =
                glm::translate(glm::mat4(1), glm::vec3(0, -static_cast<float>(kPlayerEye), 0));
            const glm::mat4 view =
                glm::scale(eye, glm::vec3(left ? -1 : 1, 1, -1) * (kBedrockPlayerModelScale / 16.0f));
            return glm::translate(view, arm.position + shoulder) * attachable::EulerZYX(arm.rotation);
        }
    }
    float WalkStep(float horizontal, bool onGround, bool sneaking) {
        return onGround && !sneaking && horizontal <= 8.0f ? horizontal : 0.0f;
    }

    float CameraBobAmount(float previous, float horizontal, bool walking) {
        const float target = walking ? std::min(horizontal, 0.1f) : 0.0f;
        return previous + (target - previous) * 0.08f;
    }

    glm::mat4 CameraBob(float distance, float amount, float pitch) {
        using physics::bds::CurrentSineEntry;
        using physics::bds::SineIndex;
        const float cycle = std::abs(distance) < 32768.0f ? distance : std::fmod(distance, 2.0f);
        const float phase = -cycle * pi * 10430.378f;
        const float sine = CurrentSineEntry(SineIndex(phase));
        const float cosine = CurrentSineEntry(SineIndex(phase + 16384.0f));
        const float roll = glm::radians(amount * sine * 3.0f * 0.6f);
        const glm::mat4 bank = glm::rotate(glm::mat4(1), roll, glm::vec3(0, 0, 1));
        const glm::vec4 step(amount * sine * 0.65f * 0.6f * 0.6f, amount * std::abs(cosine) * 1.75f * 0.6f, 0,
                             0);
        // The camera offset is yaw-aligned. Undo the bank for the offset, then project it into the pitched view.
        const glm::vec4 level = glm::transpose(bank) * step;
        const float tilt = glm::radians(pitch);
        return glm::translate(bank, glm::vec3(level.x, level.y * std::cos(tilt), -level.y * std::sin(tilt)));
    }

    attachable::BoneXform FirstPersonArm(float attack, float equip) {
        const float t = std::clamp(attack, 0.0f, 1.0f);
        const float envelope = t == 1 ? 0 : std::sin(pi * t);
        const float pull = envelope * (1 - t) * (1 - t);
        const float push = envelope * t;
        const float across = std::sin(glm::radians(112 * push));
        attachable::BoneXform arm;
        arm.position = {13.5f - across * std::min(7.0f, 15.5f * across),
                        -10 - 10 * equip + 7.5f * std::sin(glm::radians(200 * pull)) - 15 * push,
                        12 + 1.75f * std::sin(glm::radians(120 * push))};
        arm.rotation = glm::vec3(95, -45, 115) + glm::vec3(-60, 40, 20) * std::sin(glm::radians(280 * pull));
        return arm;
    }

    glm::mat4 ArmTransform(float attack, float equip, bool left, bool slim) {
        const auto arm = FirstPersonArm(attack, equip);
        // Hand meshes are in pixels relative to the shoulder with Y down.
        const float side = left ? -1.0f : 1.0f;
        const glm::mat4 view = glm::scale(glm::mat4(1), glm::vec3(side, 1, -1) / 16.0f);
        const glm::vec3 shoulder(-5, (slim ? 21.5f : 22.0f) - static_cast<float>(kPlayerEye) * 16, 0);
        return glm::translate(view, arm.position + shoulder) * attachable::EulerZYX(arm.rotation) *
               glm::scale(glm::mat4(1), glm::vec3(side, -1, 1));
    }

    glm::mat4 ItemTransform(float attack, float equip, bool left) {
        using physics::bds::CurrentSineEntry;
        using physics::bds::SineIndex;
        // Ordinary items swing in view space before the model's resting grip is applied.
        // Bedrock's view X axis is reversed relative to ours, including yaw and roll.
        const float side = left ? -1.0f : 1.0f;
        const float t = attack > 0.0f && attack < 1.0f ? attack : 0.0f;
        const auto sine = [](float angle) {
            return CurrentSineEntry(SineIndex(angle * 10430.378f));
        };
        const float phase = std::sqrt(t) * pi;
        const float arc = sine(phase);
        const glm::vec3 grip(side * (0.56f - 0.4f * arc), -0.52f - 0.6f * equip + 0.2f * sine(2 * phase),
                             -0.72f - 0.2f * sine(t * pi));
        auto item = glm::translate(glm::mat4(1), grip);
        // Swing in the 45-degree grip frame, then undo that basis since the
        // first-person model supplies its own resting orientation.
        item = glm::rotate(item, glm::radians(side * (45 - 20 * sine(t * t * pi))), glm::vec3(0, 1, 0));
        item = glm::rotate(item, glm::radians(-side * 20 * arc), glm::vec3(0, 0, 1));
        item = glm::rotate(item, glm::radians(-80 * arc), glm::vec3(1, 0, 0));
        return glm::rotate(item, glm::radians(-side * 45), glm::vec3(0, 1, 0));
    }

    glm::vec2 FirstPersonSwapOffsets(glm::vec2 equip, std::string_view offhandItem, bool blocking) {
        const bool shield = offhandItem == "minecraft:shield";
        const bool map = offhandItem == "minecraft:filled_map";
        return {blocking && shield ? 0.0f : equip.x, !blocking && (shield || map) ? 0.0f : equip.y};
    }

    MapPose FirstPersonMapPose(float pitch, float attack, float equip, bool twoHanded, bool left, bool slim) {
        const float side = left ? -1.0f : 1.0f;
        const float t = std::clamp(attack, 0.0f, 1.0f);
        const float swing = std::sqrt(t) * pi;
        const float mapAngle = std::clamp(1.0f - pitch / 45.0f + 0.1f, 0.0f, 1.0f);
        const float tilt = twoHanded ? (1.0f - std::cos(mapAngle * pi)) * 0.5f : 0.0f;
        const glm::vec3 travel(-side * 0.4f * std::sin(swing), 0.2f * std::sin(swing * 2) - 1.2f * equip,
                               -0.2f * std::sin(t * pi));
        const glm::vec3 center =
            twoHanded ? glm::vec3(0, 0.04f - 0.5f * tilt, -0.72f) : glm::vec3(side * 0.59f, -0.20f, -0.81f);
        const glm::mat4 paper = glm::translate(glm::mat4(1), center + travel) *
                                attachable::EulerZYX({85 * tilt, 0, 0}) *
                                glm::scale(glm::mat4(1), glm::vec3(twoHanded ? 0.76f : 0.44f));

        const float armAngle = twoHanded ? std::clamp(1.0f - pitch / 45.1f, 0.0f, 1.0f) : 0.0f;
        const float envelope = std::sin((1.0f - t) * pi);
        const auto arm = [&](bool armLeft) {
            const bool opposite = twoHanded ? armLeft != left : armLeft;
            if (twoHanded) {
                glm::vec3 rotation = opposite ? glm::vec3(40, -20, -155) : glm::vec3(77.5f, 7.5f, 160);
                rotation.x += 90 * armAngle;
                if (opposite)
                    rotation.y += 15 * std::sin(glm::radians(100 * envelope * (1 - t)));
                const float scale = (opposite ? 1.15f : 1.0f) * kBedrockPlayerModelScale / 16.0f;
                glm::mat4 pose = glm::scale(glm::mat4(1), glm::vec3(side, 1, -1) * scale) *
                                 attachable::EulerZYX(rotation) *
                                 glm::scale(glm::mat4(1), glm::vec3(side, -1, 1));
                // Place the wrist behind the paper so the camera-space arm follows its pitch and equip motion.
                const float gripSide = armLeft ? -1.0f : 1.0f;
                const glm::vec4 grip = paper * glm::vec4(gripSide * 0.44f, -0.44f, -0.20f, 1);
                const glm::vec4 wrist(gripSide * (slim ? -0.5f : -1.0f), 10, 0, 1);
                pose[3] += grip - pose * wrist;
                return pose;
            }
            const glm::vec3 position(armLeft ? -9.5f : 9.5f, slim ? 12.75f : 13.75f, slim ? 12.0f : 11.5f);
            const glm::mat4 eye = glm::translate(glm::mat4(1), travel - glm::vec3(0, kPlayerEye, 0));
            const glm::mat4 view = glm::scale(eye, glm::vec3(1, 1, -1) * (kBedrockPlayerModelScale / 16.0f));
            return glm::translate(view, position) *
                   attachable::EulerZYX({195, 182.5f, armLeft ? 2.5f : -5.0f}) *
                   glm::scale(glm::mat4(1), glm::vec3(0.75f, -0.75f, 0.75f));
        };
        return {paper, arm(false), arm(true)};
    }

    glm::mat4 FirstPersonConsumeTransform(float usedTicks, float duration, float equip, float aspect,
                                          bool left) {
        const float remaining = std::clamp(duration - usedTicks, 0.0f, duration);
        const float fraction = remaining / duration;
        const float ease = 1.0f - std::pow(fraction, 27.0f);
        const float bob = fraction < 0.8f ? 0.1f * std::abs(std::cos(remaining * pi / 4)) : 0.0f;
        const float wideScreen = 1.0f + 0.2f * std::max(aspect / (16.0f / 9.0f) - 1.0f, 0.0f);
        // Perlin applies the held sprite's display transform after this motion.
        const glm::vec3 framing = ease * glm::vec3(0.13f, -0.07f, 0);
        const glm::mat4 side = glm::scale(glm::mat4(1), glm::vec3(left ? -1.0f : 1.0f, 1, 1));
        glm::mat4 m =
            glm::translate(side, framing + glm::vec3(0.55f * ease, bob - 0.5f * ease * wideScreen, 0));
        m = glm::rotate(m, glm::radians(90.0f * ease), glm::vec3(0, 1, 0));
        m = glm::rotate(m, glm::radians(10.0f * ease), glm::vec3(1, 0, 0));
        m = glm::rotate(m, glm::radians(30.0f * ease), glm::vec3(0, 0, 1));
        return glm::translate(m, glm::vec3(0.56f, -0.52f - 0.6f * equip, -0.72f));
    }

    glm::mat4 FirstPersonGoatHornTransform(float equip, bool left) {
        const float side = left ? -1.0f : 1.0f;
        // The horn rises across the crosshair for the duration of the hold.
        const glm::vec3 position(-0.048f, -0.118f - 10.0f / 16 * equip, -0.352f);
        const glm::mat4 mirror = glm::scale(glm::mat4(1), glm::vec3(side, 1, 1));
        return glm::translate(mirror, position) * attachable::EulerZYX({-17, -61, 15}) *
               glm::scale(glm::mat4(1), glm::vec3(0.68f)) * glm::translate(glm::mat4(1), glm::vec3(-0.5f));
    }

    glm::mat4 GoatHornAttachmentTransform(bool left) {
        const float side = left ? -1.0f : 1.0f;
        return glm::translate(glm::mat4(1), glm::vec3(0, -1.5f, -1)) *
               attachable::EulerZYX({70, -40 * side, 0}) *
               glm::scale(glm::mat4(1), glm::vec3(side * 10, 10, 10)) *
               glm::translate(glm::mat4(1), glm::vec3(-0.875f, -0.375f, -0.5f));
    }

    glm::mat4 HeavyCoreAttachmentTransform(bool left) {
        return glm::scale(glm::translate(glm::mat4(1), glm::vec3(left ? 1 : -1, 0, -2)), glm::vec3(0.7f));
    }

    glm::mat4 HeldSpriteTransform(bool tool, bool left) {
        const auto turn = [](const glm::mat4& m, float degrees, glm::vec3 axis) {
            return glm::rotate(m, glm::radians(degrees), axis);
        };
        const glm::vec3 x(1, 0, 0), y(0, 1, 0), z(0, 0, 1);
        glm::mat4 m = glm::translate(glm::mat4(1), glm::vec3(-1, 7, 1) / 16.0f);
        if (tool) {
            m = glm::translate(turn(m, 180, y), glm::vec3(left ? 0.0f : 0.1f, 0.265f, 0));
            m = turn(turn(glm::scale(m, glm::vec3(0.625f)), 80, x), 45, y);
        } else {
            m = glm::scale(glm::translate(m, glm::vec3(0.3125f, 0.1875f, -0.1875f)), glm::vec3(0.375f));
            m = turn(turn(turn(m, 60, z), -90, x), 20, z);
        }
        m = turn(turn(glm::scale(m, glm::vec3(1.5f)), 50, y), 335, z);
        // The game's sprite runs from its right edge backwards and lies behind its origin.
        m = glm::translate(m, glm::vec3(0.075f, -0.245f, -0.1f - 1.0f / 32));
        return glm::translate(turn(m, 180, y), glm::vec3(0, 0, -0.5f));
    }

    namespace {
        float BrushStroke(float usedTicks) {
            if (usedTicks < 0)
                return 0;
            const float tick = std::fmod(usedTicks, 10.0f);
            return tick >= 2 && tick < 4 ? -1.0f : tick >= 6 && tick < 8 ? 1.0f : 0.0f;
        }
    }

    attachable::BoneXform BrushGrip(float usedTicks, bool left) {
        const float side = left ? -1.0f : 1.0f;
        const float stroke = BrushStroke(usedTicks);
        attachable::BoneXform grip;
        grip.position = {side * (-7 + 1.5f * std::abs(stroke)), -1, -1 + 3 * stroke};
        grip.rotation = {20, side * (-30 + 30 * stroke), side * -10};
        grip.scale = glm::vec3(1.5f);
        return grip;
    }

    glm::mat4 FirstPersonBrushTransform(float usedTicks, float attack, float equip, bool left) {
        const bool brushing = usedTicks >= 0;
        const float side = left ? -1.0f : 1.0f;
        const float stroke = BrushStroke(usedTicks);
        const glm::mat4 item = ItemTransform(brushing ? 0.0f : attack, equip, left);
        const glm::vec3 grip = brushing ? glm::vec3(side * (-0.12f + 0.31f * stroke), -0.13f, -0.04f)
                                        : glm::vec3(side * 0.15f, 0.17f, -0.05f);
        const glm::vec3 rotation = brushing ? glm::vec3(37, side * (10 + 35 * stroke), side * 22)
                                            : glm::vec3(0, side * -20, side * -18);
        return glm::translate(item, grip) * attachable::EulerZYX(rotation) *
               glm::scale(glm::mat4(1), glm::vec3(side * 0.7f, 0.7f, 0.7f)) *
               glm::translate(glm::mat4(1), glm::vec3(-0.5f));
    }

    glm::mat4 BrushSpriteTransform(bool left) {
        const float side = left ? -1.0f : 1.0f;
        const auto rest = BrushGrip(-1, left);
        // The authored pose expects an item origin displaced from Perlin's wrist anchor.
        const auto toRest = glm::transpose(glm::mat3(attachable::EulerZYX(rest.rotation)));
        const glm::vec3 origin = toRest * -rest.position / rest.scale;
        return glm::translate(glm::mat4(1), origin) * attachable::EulerZYX({0, 90 * side, 22 * side}) *
               glm::scale(glm::mat4(1), glm::vec3(side * 10, 10, 10)) *
               glm::translate(glm::mat4(1), glm::vec3(-0.27f, -0.27f, -0.5f));
    }

    glm::mat4 FirstPersonWrist(float attack, float equip, bool left, bool slim, float bob) {
        return glm::translate(FirstPersonShoulder(attack, equip, left, slim), glm::vec3(-1, -7 + bob, 0));
    }

    glm::mat4 FirstPersonSpyglassTransform(float attack, float equip, bool left, bool slim, float bob) {
        return glm::translate(FirstPersonWrist(attack, equip, left, slim, bob), glm::vec3(2, 1, -1)) *
               attachable::EulerZYX({58, -48, -44});
    }

    glm::mat4 SpyglassAttachmentTransform(bool scoped, bool left) {
        const glm::mat4 mirror = glm::scale(glm::mat4(1), glm::vec3(left ? -1 : 1, 1, 1));
        // The authored positions are relative to a 24-pixel reference above the binding pivot.
        const glm::vec3 position = scoped ? glm::vec3(-1, 3, -3) : glm::vec3(1, -2, 0);
        return glm::translate(mirror, position) * attachable::EulerZYX({0, -90, 0});
    }

    bool ShieldBlocksInHand(std::string_view mainItem, std::string_view offItem, bool mainHand,
                            bool preferMain) {
        const bool mainShield = mainItem == "minecraft:shield";
        const bool offShield = offItem == "minecraft:shield";
        return mainHand ? mainShield && (preferMain || !offShield) : offShield && !(preferMain && mainShield);
    }

    glm::mat4 FirstPersonShieldTransform(bool mainHand, bool left, bool slim, float attack, float equip,
                                         float blockTicks, bool drawingBow, float bob) {
        const bool blocking = blockTicks >= 0;
        const float raise = std::clamp(blockTicks * 0.5f, 0.0f, 1.0f);
        if (mainHand) {
            const glm::mat4 arm = FirstPersonShoulder(attack, equip, left, slim);
            glm::vec3 grip(4.3f, 19.0f + bob, 0.4f);
            glm::vec3 rotation(91, 65, -43);
            if (blocking) {
                grip += glm::vec3(-2, -2 * raise, -2 * raise);
                rotation.y -= 12;
            }
            // Perlin's separate hand camera needs the plate in front of its near plane.
            const glm::vec3 framing(left ? -0.5f : 0.5f, 0.30f, -0.55f);
            return glm::translate(glm::mat4(1), framing) * glm::translate(arm, grip) *
                   attachable::EulerZYX(rotation);
        }

        const glm::mat4 eye = glm::translate(glm::mat4(1), glm::vec3(0, -static_cast<float>(kPlayerEye), 0));
        const glm::mat4 view =
            glm::scale(eye, glm::vec3(left ? 1 : -1, 1, -1) * (kBedrockPlayerModelScale / 16.0f));
        const float shoulderHeight = slim ? 21.5f : 22.0f;
        glm::vec3 grip(-2.0f, shoulderHeight - 19.8f - 10 * equip, drawingBow ? -20.0f : 10.1f);
        glm::vec3 rotation(1, 176, -2.5f);
        if (blocking) {
            grip += glm::vec3(0.5f, 3.2f * raise, drawingBow ? 0.0f : 1.5f * raise);
            rotation.z += 10;
        }
        return glm::translate(view, grip) * attachable::EulerZYX(rotation);
    }

    glm::mat4 ShieldAttachmentTransform(bool mainHand, bool left) {
        const glm::mat4 mirror = glm::scale(glm::mat4(1), glm::vec3(left == mainHand ? -1 : 1, 1, 1));
        // The authored position counts from the model's own pivot, 24 pixels above the hand.
        const glm::vec3 position(mainHand ? 0.6f : -0.6f, 0.5f, 12.3f);
        return glm::translate(mirror, position) * attachable::EulerZYX({-90, 0, 90}) *
               glm::scale(glm::mat4(1), glm::vec3(mainHand ? 1 : -1, -1, mainHand ? -1 : 1));
    }

    glm::mat4 FirstPersonTridentTransform(float usedTicks, float attack, float equip, bool left, bool slim,
                                          bool riptide, float bob, double life) {
        const bool raising = usedTicks >= 0;
        const glm::mat4 arm = FirstPersonShoulder(raising || riptide ? 0.0f : attack, equip, left, slim);
        const glm::vec3 wrist(-1, -7 + bob, 0);
        glm::vec3 grip(-7, -3, -2);
        glm::vec3 rotation(152, -9, 25);
        if (riptide) {
            grip = {-2, -7, -10};
            rotation = {180, 60, -36};
        } else if (raising) {
            const float charge = std::min(usedTicks / 10.0f, 1.0f);
            const float lift = std::min(charge * 4.0f, 1.0f);
            const float settle = std::max(charge - 0.25f, 0.0f) * 1.33f;
            grip += glm::vec3(6, -3, 8) + lift * glm::vec3(-6.5f, -3, -16.5f) + settle * glm::vec3(-4, 3, 0);
            rotation += glm::vec3(30, -20, -65);
            if (charge == 1) {
                const float phase = glm::radians(static_cast<float>(std::fmod(life, 72.0)));
                grip.y += 0.1f * std::sin(1300 * phase) - 0.5f * std::sin(45 * phase);
            }
        }
        return glm::translate(arm, wrist + grip) * attachable::EulerZYX(rotation);
    }

    glm::mat4 TridentAttachmentTransform(bool raised, bool left) {
        const glm::mat4 mirror = glm::scale(glm::mat4(1), glm::vec3(left ? -1 : 1, 1, 1));
        const glm::vec3 position = raised ? glm::vec3(0.8f, -2.5f, 7) : glm::vec3(1.5f, -2.5f, -10.5f);
        const glm::vec3 rotation = raised ? glm::vec3(90, 178.5f, -89) : glm::vec3(97, -1.5f, -49);
        return glm::translate(mirror, position) * attachable::EulerZYX(rotation);
    }

    int BowFrame(float usedTicks) {
        if (!(usedTicks >= 0.0f))
            return 0;
        const float draw = std::min(std::floor(usedTicks), 20.0f) / 20.0f;
        const float eased = (draw * draw + 2.0f * draw) / 3.0f;
        return 1 + static_cast<int>(eased * 0.99f * 3);
    }

    glm::mat4 FirstPersonBowTransform(float usedTicks, float attack, float equip, bool left, bool slim,
                                      float bob, double life) {
        const bool pulling = usedTicks >= 0;
        const auto arm = FirstPersonArm(pulling ? 0.0f : attack, equip);
        const glm::mat4 eye = glm::translate(glm::mat4(1), glm::vec3(0, -static_cast<float>(kPlayerEye), 0));
        const glm::mat4 view =
            glm::scale(eye, glm::vec3(left ? -1 : 1, 1, -1) * (kBedrockPlayerModelScale / 16.0f));
        const glm::vec3 shoulder(-5, slim ? 21.5f : 22.0f, 0);
        glm::vec3 grip(-6.5f, -10 + bob, -3);
        glm::vec3 rotation(38, -120, -63);
        if (pulling) {
            grip += glm::vec3(-1.5f, 2.5f, -4.8f);
            rotation += glm::vec3(-53, 8, 35);
            if (usedTicks >= 10) {
                const float phase = glm::radians(static_cast<float>(std::fmod(life, 72.0)));
                grip.y += 0.1f * std::sin(1300 * phase) - 0.5f * std::sin(45 * phase);
            }
        }
        const glm::mat4 lead =
            glm::translate(view, arm.position + shoulder) * attachable::EulerZYX(arm.rotation);
        return glm::translate(lead, grip) * attachable::EulerZYX(rotation);
    }

    glm::mat4 BowAttachmentTransform(bool left) {
        const glm::mat4 mirror = glm::scale(glm::mat4(1), glm::vec3(left ? -1 : 1, 1, 1));
        return mirror * glm::translate(glm::mat4(1), glm::vec3(0.5f, -2.5f, 1));
    }

    int CrossbowChargeTicks(int quickCharge) {
        return std::max(1, 25 - 5 * std::clamp(quickCharge, 0, 5));
    }

    int CrossbowFrame(const CrossbowState& state, float usedTicks) {
        switch (state.projectile) {
        case CrossbowState::Projectile::Arrow:
            return 4;
        case CrossbowState::Projectile::Rocket:
            return 5;
        case CrossbowState::Projectile::None:
            break;
        }
        if (!(usedTicks >= 0.0f))
            return -1;
        const float duration = static_cast<float>(CrossbowChargeTicks(state.quickCharge));
        const float pull = std::min(std::floor(usedTicks), duration) / duration;
        const float eased = (pull * pull + 2.0f * pull) / 3.0f;
        return static_cast<int>(eased * 0.99f * 5.0f);
    }

    std::string_view JavaCrossbowItem(const CrossbowState& state, float usedTicks) {
        switch (state.projectile) {
        case CrossbowState::Projectile::Arrow:
            return "minecraft:crossbow_arrow";
        case CrossbowState::Projectile::Rocket:
            return "minecraft:crossbow_firework";
        case CrossbowState::Projectile::None:
            break;
        }
        if (!(usedTicks >= 0.0f))
            return "minecraft:crossbow";
        const float pull = usedTicks / static_cast<float>(CrossbowChargeTicks(state.quickCharge));
        return pull >= 1.0f    ? "minecraft:crossbow_pulling_2"
               : pull >= 0.58f ? "minecraft:crossbow_pulling_1"
                               : "minecraft:crossbow_pulling_0";
    }

    bool CrossbowAwaitsLoad(const CrossbowState& state, int drawnTicks) {
        const int charge = CrossbowChargeTicks(state.quickCharge);
        return state.projectile == CrossbowState::Projectile::None && drawnTicks >= charge - 1 &&
               drawnTicks < charge + 10;
    }

    CrossbowHandPose FirstPersonCrossbowPose(const CrossbowState& state, float usedTicks, float attack,
                                             float equip, bool left, bool slim, float bob, double life) {
        const float side = left ? -1.0f : 1.0f;
        const glm::mat4 eye = glm::translate(glm::mat4(1), glm::vec3(0, -static_cast<float>(kPlayerEye), 0));
        constexpr float pixelsToBlocks = kBedrockPlayerModelScale / 16.0f;
        const glm::mat4 view = glm::scale(eye, glm::vec3(side, 1, -1) * pixelsToBlocks);
        const float shoulderHeight = slim ? 21.5f : 22.0f;
        const auto arm = FirstPersonArm(attack, equip);
        const glm::mat4 lead = glm::translate(view, arm.position + glm::vec3(-5, shoulderHeight, 0)) *
                               attachable::EulerZYX(arm.rotation);
        const float remaining = 1.0f - usedTicks / static_cast<float>(CrossbowChargeTicks(state.quickCharge));
        const bool pulling = state.projectile == CrossbowState::Projectile::None && usedTicks >= 0;
        const bool twoHanded = pulling && remaining > 0 && remaining < 1;
        glm::vec3 wrist(-1, -7 + bob, 0);
        glm::vec3 rotation(0);
        glm::vec3 scale(1);
        CrossbowHandPose pose;
        if (twoHanded) {
            wrist = {-1, -5, 3.5f - 1.5f * remaining};
            rotation = {-20, -15, -30};
            scale.y = 1.15f - 0.15f * remaining;
            const glm::vec3 support(4.5f - 3.5f * remaining, shoulderHeight - 2.8f, 8.25f + remaining);
            pose.supportArm = glm::translate(view, support) * attachable::EulerZYX({165, -60, 45}) *
                              glm::scale(glm::mat4(1), 0.4f * glm::vec3(side, -1, 1));
        }
        float shake = 0;
        if (pulling && usedTicks >= 10) {
            const float phase = glm::radians(static_cast<float>(std::fmod(life, 72.0)));
            shake = 0.1f * std::sin(1300 * phase) - 0.25f * std::sin(45 * phase);
        }
        // Fit the stock grip to Perlin's hand projection, which is centred at the player's eye.
        const glm::vec3 framing =
            twoHanded ? glm::vec3(-side * 0.35f, 0.9f, -0.25f) : glm::vec3(0, 0.6f, -0.2f);
        pose.item = glm::translate(glm::mat4(1), framing) * glm::translate(lead, wrist) *
                    attachable::EulerZYX(rotation) * glm::scale(glm::mat4(1), scale) *
                    glm::translate(glm::mat4(1), glm::vec3(13, 7 + shake, 2)) *
                    attachable::EulerZYX({-9, 60, -47});
        return pose;
    }

    glm::mat4 CrossbowAttachmentTransform(bool left) {
        const glm::mat4 mirror = glm::scale(glm::mat4(1), glm::vec3(left ? -1 : 1, 1, 1));
        return mirror * glm::translate(glm::mat4(1), glm::vec3(0.5f, -0.5f, -1.5f)) *
               attachable::EulerZYX({0, -3, 3.25f});
    }

    SpearMotion SampleSpear(const perlin::bedrock::SpearTiming& timing, float attack, float useTicks) {
        SpearMotion motion;
        if (useTicks >= 0.0f) {
            const float raisedAt = static_cast<float>(timing.raiseTicks);
            const float dismountEnds = raisedAt + timing.dismountTicks;
            const float knockbackEnds = raisedAt + timing.knockbackTicks;
            const float damageEnds = raisedAt + timing.damageTicks;
            const float raise = Phase(useTicks, 0, raisedAt);
            const float start = Phase(raise, 0, 0.5f);
            const float middle = Phase(raise, 0.5f, 0.8f);
            const float end = Phase(raise, 0.8f, 1);
            const float sway = Phase(useTicks, dismountEnds - 20, dismountEnds);
            const float lower = EaseInOutElastic(Phase(useTicks - 20, knockbackEnds - 40, knockbackEnds));
            const float recover = Phase(useTicks, damageEnds - 5, damageEnds);
            const float intensity = 2 * (std::sqrt(sway * (2 - sway)) + std::sqrt(1 - recover * recover) - 1);
            const float slow = std::sin(glm::radians(useTicks * 19)) * intensity;
            const float fast = std::sin(glm::radians(useTicks * 30)) * intensity;
            const float across = (start - end) * 0.05f + slow * 0.005f;
            motion.firstPosition = glm::vec3(across, (middle - start) * 0.075f + fast * 0.01f, across);
            motion.firstRotation = {0, 20 * (raise + lower - 2 * recover) + slow * 0.5f,
                                    -60 * EaseInOutBack(raise) - 25 * lower + 85 * recover + fast * 0.5f};
            motion.firstRoll = -50 * Phase(raise, 0.5f, 0.55f) + 90 * sway - 40 * recover;
            motion.armRotation = {-40 * start + 30 * middle - 20 * end + 20 * lower + 10 * recover +
                                      0.6f * slow,
                                  fast, 0.5f * slow};
            motion.thirdPitch = 60 * (raise - recover);
            motion.thirdRoll = 90 * (sway - raise);
        } else if (attack > 0.0f && attack < 1.0f) {
            const float duration = static_cast<float>(timing.swingTicks) / 20;
            const float raise = (1 - std::cos(pi * Phase(attack, 0, 0.05f / duration))) / 2;
            const float thrust = Phase(attack, 0.05f / duration, 0.2f / duration);
            const float strike = thrust * thrust;
            const float recover = EaseInOutExpo(Phase(attack, 1 - 0.6f / duration, 1));
            motion.firstPosition = {(raise - strike) * 0.1f, (recover - raise) * 0.075f,
                                    (raise - strike) * 0.65f};
            motion.firstRotation = {0, 20 * (raise - recover), 60 * (recover - raise)};
            motion.firstRoll = 40 * (raise - recover);
            motion.armRotation.x = 90 * raise - 120 * strike + 30 * recover;
            motion.thirdPitch = 60 * (strike - recover);
            motion.thirdReach = (recover - strike) * 0.15f;
        }
        return motion;
    }

    float SpearRecoilOffset(float seconds) {
        if (!(seconds >= 0.0f && seconds < 0.5f))
            return 0.0f;
        if (seconds < 0.05f)
            return 1.5f / 16 * (seconds / 0.05f);
        if (seconds < 0.1f)
            return std::lerp(1.5f, 7.5f, Phase(seconds, 0.05f, 0.1f)) / 16;
        if (seconds < 0.2f)
            return std::lerp(7.5f, 6.0f, Phase(seconds, 0.1f, 0.2f)) / 16;
        return 6.0f / 16 * (1 - Phase(seconds, 0.2f, 0.5f));
    }

    glm::mat4 SpearAttachmentTransform(float roll, float reach, bool left) {
        const glm::mat4 mirror = glm::scale(glm::mat4(1), glm::vec3(left ? -1 : 1, 1, 1));
        return glm::translate(glm::mat4(1), glm::vec3(0, 0, -27 + reach)) *
               attachable::EulerZYX({0, 0, roll}) * mirror;
    }

    glm::mat4 FirstPersonSpearTransform(const SpearMotion& motion, float equip, bool left, bool slim,
                                        float recoil, float bob) {
        const glm::mat4 arm = FirstPersonShoulder(0, equip, left, slim);
        // The item bone follows the arm's resting pose during a spear jab.
        const glm::vec3 wrist = glm::vec3(-2.5f, -5 + bob, 3.5f) + kSpearMotionScale * motion.firstPosition;
        return glm::translate(arm, wrist) *
               attachable::EulerZYX(glm::vec3(45, 55, -12.5f) + motion.firstRotation) *
               SpearAttachmentTransform(-20 + motion.firstRoll, recoil * 16, false);
    }

    glm::mat4 SpearItemTransform(const SpearMotion& motion, float equip, bool left, float recoil) {
        const glm::mat4 rest = attachable::EulerZYX({45, 55, -12.5f});
        const glm::mat4 turn = attachable::EulerZYX(glm::vec3(45, 55, -12.5f) + motion.firstRotation);
        const glm::mat4 roll = attachable::EulerZYX({0, 0, motion.firstRoll});
        const glm::vec3 grip =
            glm::vec3(0.56f - 1.5f / 16, -0.52f + 2.0f / 16 - 0.625f * equip, -0.72f + 3.5f / 16) +
            motion.firstPosition;
        const glm::mat4 item = glm::translate(glm::mat4(1), grip) *
                               glm::translate(turn * roll, glm::vec3(0, 0, recoil)) * glm::transpose(rest);
        const glm::mat4 mirror = glm::scale(glm::mat4(1), glm::vec3(-1, 1, 1));
        return left ? mirror * item * mirror : item;
    }

    glm::vec3 HandBob(float distance, float amount) {
        const float phase = pi * distance;
        return glm::vec3(-9.75f * std::sin(phase), -15 * std::abs(std::cos(phase)), 0) * (amount / 16);
    }
}
