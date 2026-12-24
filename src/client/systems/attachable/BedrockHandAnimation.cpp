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

        constexpr float pixel = kBedrockPlayerModelScale / 16.0f;

        // The player model in front of the camera, in model pixels.
        glm::mat4 FirstPersonModel(bool left) {
            constexpr float feet = pixel / 8 - static_cast<float>(kPlayerEye);
            return glm::scale(glm::translate(glm::mat4(1), glm::vec3(0, feet, 0)),
                              glm::vec3(left ? -1 : 1, 1, -1) * pixel);
        }

        constexpr float ShoulderHeight(bool slim) {
            return slim ? 21.5f : 22.0f;
        }

        glm::mat4 FirstPersonShoulder(float attack, float equip, bool left, bool slim) {
            const auto arm = FirstPersonArm(attack, equip);
            return glm::translate(FirstPersonModel(left),
                                  arm.position + glm::vec3(-5, ShoulderHeight(slim), 0)) *
                   attachable::EulerZYX(arm.rotation);
        }

        // An attachment that names its bone hangs 24 pixels below it, turned around its own pivot.
        glm::vec3 BoundTo(const glm::vec3& bone, const glm::vec3& pivot) {
            return bone + pivot - glm::vec3(0, 24, 0);
        }
        glm::mat4 turn(const glm::mat4& m, float degrees, glm::vec3 axis) {
            return glm::rotate(m, glm::radians(degrees), axis);
        }

        // Every flat item leans the same way in a hand, whichever way it is seen.
        glm::mat4 LeanSprite(const glm::mat4& hand) {
            const glm::vec3 y(0, 1, 0), z(0, 0, 1);
            glm::mat4 m = glm::rotate(glm::scale(hand, glm::vec3(1.5f)), glm::radians(50.0f), y);
            m = glm::rotate(m, glm::radians(335.0f), z);
            // The game's sprite runs from its right edge backwards and lies behind its origin.
            m = glm::translate(m, glm::vec3(0.075f, -0.245f, -0.1f - 1.0f / 32));
            return glm::translate(glm::rotate(m, glm::radians(180.0f), y), glm::vec3(0, 0, -0.5f));
        }
        glm::vec3 RestingGrip(float equip) {
            return {0.56f, -0.52f - 0.6f * equip, -0.72f};
        }
        constexpr glm::vec3 kWrist(-1, -7, 0);
        constexpr glm::vec3 kShieldPivot(1, 15.5f, 3);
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

    glm::mat4 HandView(float distance, float amount) {
        const float phase = -pi * std::fmod(distance, 2.0f);
        const float across = amount * std::sin(phase), up = amount * std::abs(std::cos(phase));
        glm::mat4 view = glm::translate(glm::mat4(1), glm::vec3(0.65f * across, -up, 0));
        view = glm::rotate(view, glm::radians(3 * across), glm::vec3(0, 0, 1));
        return glm::rotate(view, glm::radians(5 * amount * std::abs(std::cos(phase - 0.2f))),
                           glm::vec3(1, 0, 0));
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
        // Hand meshes are in pixels relative to the shoulder with Y down.
        return FirstPersonShoulder(attack, equip, left, slim) *
               glm::scale(glm::mat4(1), glm::vec3(left ? -1 : 1, -1, 1));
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

    glm::mat4 SpriteGrip(bool rod) {
        return LeanSprite(
            glm::scale(glm::rotate(glm::mat4(1), glm::radians(rod ? 225.0f : 45.0f), glm::vec3(0, 1, 0)),
                       glm::vec3(0.4f)));
    }

    glm::mat4 OffhandSpriteGrip(bool tool) {
        const glm::vec3 x(1, 0, 0), y(0, 1, 0), z(0, 0, 1);
        glm::mat4 m = glm::translate(glm::mat4(1), {0.56f, 0.52f, 0.72f});
        if (tool) {
            m = glm::translate(m, {-0.6875f, -0.125f, -1.53125f});
            m = turn(turn(turn(m, -10, y), 70, x), 80, z);
        } else {
            m = glm::translate(turn(m, 90, x), {-1.25f, -1.125f, 0});
            m = glm::translate(turn(turn(m, -80, z), -20, y), {-0.3125f, 0.25f, -0.03125f});
        }
        // The game's sprite lies on its back here.
        return turn(glm::translate(m, {0, 1.0f / 32 - 0.5f, 1}), -90, x);
    }

    glm::vec2 FirstPersonSwapOffsets(glm::vec2 equip, std::string_view mainItem, std::string_view offhandItem,
                                     bool blocking, bool twoHands) {
        const bool shield = offhandItem == "minecraft:shield";
        const bool map = offhandItem == "minecraft:filled_map";
        if (twoHands)
            return {blocking && mainItem != "minecraft:shield" ? 0.0f : equip.x,
                    !blocking && map ? 0.0f : equip.y};
        return {blocking && shield ? 0.0f : equip.x, !blocking && (shield || map) ? 0.0f : equip.y};
    }

    MapPose FirstPersonMapPose(float pitch, float attack, float equip, bool twoHanded, bool left, bool slim) {
        const float side = left ? -1.0f : 1.0f;
        const float t = attack < 1.0f ? std::max(attack, 0.0f) : 0.0f;
        const float sweep = std::sin(std::sqrt(t) * pi), dip = std::sin(std::sqrt(t) * 2 * pi);
        const glm::vec3 travel(twoHanded ? -side * 0.4f * sweep : 0.0f, 0.2f * dip - 1.2f * equip,
                               -0.2f * std::sin(t * pi));
        glm::mat4 paper = glm::translate(glm::mat4(1), travel + glm::vec3(0, 0.04f, -0.72f));
        if (twoHanded) {
            const float level = std::clamp(1.1f - pitch / 45.0f, 0.0f, 1.0f);
            const float tilt = (1.0f - std::cos(level * pi)) * 0.5f;
            paper = glm::translate(paper, glm::vec3(0, -0.5f * tilt, 0));
            paper = glm::rotate(paper, glm::radians(-85 * tilt), glm::vec3(1, 0, 0));
            paper = glm::rotate(paper, glm::radians(-side * 20 * std::sin(t * t * pi)), glm::vec3(0, 1, 0));
            paper = glm::rotate(paper, glm::radians(-20 * sweep), glm::vec3(1, 0, 0));
            paper = glm::rotate(paper, glm::radians(side * 80 * sweep), glm::vec3(0, 0, 1));
        } else {
            paper = glm::translate(paper, glm::vec3(side * 0.513f, -0.19f, 0.095f));
        }
        paper = glm::scale(paper, glm::vec3(twoHanded ? 0.76f : 0.38f));

        const float envelope = t > 0.0f ? std::sin(t * pi) : 0.0f;
        const auto swing = [](float degrees) {
            return std::sin(glm::radians(degrees));
        };
        const float across = swing(112 * envelope * t), forward = swing(120 * envelope * t);
        const float lift = swing(200 * envelope * (1 - t) * (1 - t));
        const float level = std::clamp(1.0f - pitch / 45.1f, 0.0f, 1.0f);
        const float shortArm = 22.0f - ShoulderHeight(slim);
        const auto arm = [&](bool armLeft) {
            glm::vec3 position, rotation;
            float scale = 0.75f;
            const bool support = twoHanded && armLeft != left;
            if (support) {
                position = {-11.25f - 10.75f * across,
                            11.25f - shortArm - 8 * level + 3.75f * lift - 1.25f * envelope * t,
                            9 + shortArm - 8 * level + 5.75f * forward};
                rotation = {40 + 90 * level, -20 + 15 * swing(100 * envelope * (1 - t)), -155};
                scale = 1.15f;
            } else if (twoHanded) {
                position = {7.5f - 6.25f * across, 14.5f - shortArm - 8 * level + 1.75f * lift - 10 * equip,
                            5.25f + shortArm - 8 * level + 5.25f * forward};
                rotation = {77.5f + 90 * level, 7.5f, 160};
                scale = 1;
            } else {
                position = {armLeft ? -9.5f : 9.5f, 13.75f + 2.75f * lift - 3 * envelope * t - 10 * equip,
                            11.5f + 3.5f * forward};
                rotation = {195, 182.5f, armLeft ? 2.5f : -5.0f};
            }
            const bool mirrored = twoHanded && left;
            return glm::translate(FirstPersonModel(mirrored), position) * attachable::EulerZYX(rotation) *
                   glm::scale(glm::mat4(1), scale * glm::vec3(mirrored ? -1 : 1, -1, 1));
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
        const glm::mat4 side = glm::scale(glm::mat4(1), glm::vec3(left ? -1.0f : 1.0f, 1, 1));
        glm::mat4 m = glm::translate(side, glm::vec3(0.55f * ease, bob - 0.5f * ease * wideScreen, 0));
        m = glm::rotate(m, glm::radians(90.0f * ease), glm::vec3(0, 1, 0));
        m = glm::rotate(m, glm::radians(10.0f * ease), glm::vec3(1, 0, 0));
        m = glm::rotate(m, glm::radians(30.0f * ease), glm::vec3(0, 0, 1));
        return glm::translate(m, RestingGrip(equip));
    }

    glm::mat4 FirstPersonGoatHornTransform(float equip, bool left) {
        const glm::mat4 mirror = glm::scale(glm::mat4(1), glm::vec3(left ? -1 : 1, 1, 1));
        glm::mat4 m = glm::rotate(mirror, glm::radians(25.0f), glm::vec3(0, 1, 0));
        m = glm::rotate(m, glm::radians(32.742f), glm::vec3(1, 0, 0));
        m = glm::rotate(m, glm::radians(1.2f), glm::vec3(0, 0, 1));
        m = glm::translate(m, glm::vec3(-0.405f, 0.023f, 0.344f) + RestingGrip(equip));
        return m * SpriteGrip(false);
    }

    glm::mat4 HeavyCoreAttachmentTransform(bool left) {
        return glm::scale(glm::translate(glm::mat4(1), glm::vec3(left ? 1 : -1, 0, -2)), glm::vec3(0.7f));
    }

    namespace {
        constexpr glm::vec3 kItemAxes(1, -1, 1);

        // From the shoulder to the item bone. Items are drawn two pixels further in, in both hands.
        const glm::mat4 kHeldWrist = glm::translate(glm::mat4(1), glm::vec3(-1, 7, 1) / 16.0f);

        glm::mat4 FlatGrip(glm::vec3 offset, float roll, float pitch, float spin) {
            const glm::vec3 x(1, 0, 0), z(0, 0, 1);
            const glm::mat4 m = glm::scale(glm::translate(kHeldWrist, offset), glm::vec3(0.375f));
            return turn(turn(turn(m, roll, z), pitch, x), spin, z);
        }
    }

    glm::mat4 HeldSpriteTransform(HeldGrip grip, bool left) {
        const glm::vec3 x(1, 0, 0), y(0, 1, 0);
        const auto upright = [&](const glm::mat4& m) {
            return LeanSprite(turn(turn(glm::scale(m, glm::vec3(0.625f)), 80, x), 45, y));
        };
        switch (grip) {
        case HeldGrip::Tool:
            return upright(
                glm::translate(turn(kHeldWrist, 180, y), glm::vec3(left ? 0.0f : 0.1f, 0.265f, 0)));
        case HeldGrip::Rod:
            return upright(
                glm::translate(turn(kHeldWrist, 165, x), glm::vec3(left ? 0.225f : 0.1f, 0.065f, -0.0625f)));
        case HeldGrip::Arrow:
            return LeanSprite(
                FlatGrip(left ? glm::vec3(0.375f, 0.1875f, -0.125f) : glm::vec3(0.25f, 0.1875f, -0.1875f), 60,
                         -90, 20));
        case HeldGrip::Totem:
            if (left)
                return LeanSprite(FlatGrip({0.34375f, 0.125f, -0.25f}, 35, -68, 40));
            break;
        case HeldGrip::Flat:
            break;
        }
        return LeanSprite(FlatGrip({0.3125f, 0.1875f, -0.1875f}, 60, -90, 20));
    }

    glm::mat4 HeldBlockTransform(bool low) {
        const glm::mat4 m = glm::translate(kHeldWrist, glm::vec3(0, low ? 0.03125f : 0.1875f, -0.3125f));
        const glm::mat4 turned = turn(turn(m, 200, glm::vec3(1, 0, 0)), 225, glm::vec3(0, 1, 0));
        return glm::translate(glm::scale(turned, glm::vec3(0.375f)), glm::vec3(-0.5f));
    }

    glm::mat4 ShoulderOfItemBone(const glm::mat4& itemBone, bool left) {
        const glm::mat4 bone = glm::scale(itemBone, 16.0f * kItemAxes);
        return glm::translate(bone, glm::vec3(left ? -1 : 1, -7, -1) / 16.0f);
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
        const glm::mat4 mirror = glm::scale(glm::mat4(1), glm::vec3(left ? -1 : 1, 1, 1));
        if (usedTicks < 0)
            return mirror * ItemTransform(attack, equip, false) * SpriteGrip(false);
        const float stroke = std::cos(2 * pi * std::fmod(usedTicks, 10.0f) / 10);
        glm::mat4 m = glm::translate(mirror, glm::vec3(0.28f, 0.196f, -0.184f));
        m = glm::rotate(m, glm::radians(-80.0f), glm::vec3(1, 0, 0));
        m = glm::rotate(m, glm::radians(90.0f), glm::vec3(0, 1, 0));
        m = glm::rotate(m, glm::radians(75 * stroke - 15), glm::vec3(1, 0, 0));
        m = glm::translate(m, glm::vec3(0, 0.452f, 0.608f) + RestingGrip(equip));
        return m * SpriteGrip(false);
    }

    glm::mat4 FirstPersonWrist(float attack, float equip, bool left, bool slim, float bob) {
        return glm::translate(FirstPersonShoulder(attack, equip, left, slim), kWrist + glm::vec3(0, bob, 0));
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
            glm::vec3 grip(5.3f, 26, 0.4f);
            glm::vec3 rotation(91, 65, -43);
            if (blocking) {
                grip += glm::vec3(-2, -2 * raise, -2 * raise);
                rotation.y -= 12;
            }
            return glm::translate(FirstPersonWrist(attack, equip, left, slim, bob),
                                  BoundTo(grip, kShieldPivot)) *
                   attachable::EulerZYX(rotation);
        }
        glm::vec3 grip(-13.5f, -5.8f, drawingBow ? -25.0f : 5.1f);
        glm::vec3 rotation(1, 176, -2.5f);
        if (blocking) {
            grip += glm::vec3(0.5f, 3.2f * raise, drawingBow ? 0.0f : 1.5f * raise);
            rotation.z += 10;
        }
        // The other arm hangs at the player's side, on the left of the model.
        const glm::vec3 wrist(6, ShoulderHeight(slim) - 7 - 10 * equip, 0);
        return glm::translate(FirstPersonModel(!left), wrist + BoundTo(grip, kShieldPivot)) *
               attachable::EulerZYX(rotation);
    }

    glm::mat4 ShieldAttachmentTransform(bool mainHand, bool left) {
        const glm::mat4 mirror = glm::scale(glm::mat4(1), glm::vec3(left == mainHand ? -1 : 1, 1, 1));
        const glm::vec3 position = BoundTo({mainHand ? -0.4f : -1.6f, 9, 9.3f}, kShieldPivot);
        return glm::translate(mirror, position) * attachable::EulerZYX({-90, 0, 90}) *
               glm::scale(glm::mat4(1), glm::vec3(mainHand ? 1 : -1, -1, mainHand ? -1 : 1));
    }

    glm::mat4 FirstPersonTridentTransform(float usedTicks, float attack, float equip, bool left, bool slim,
                                          bool riptide, float bob, double life) {
        const bool raising = usedTicks >= 0;
        const glm::mat4 arm = FirstPersonShoulder(attack, equip, left, slim);
        const glm::vec3 wrist = kWrist + glm::vec3(0, bob, 0);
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
        return glm::translate(FirstPersonShoulder(attack, equip, left, slim), grip) *
               attachable::EulerZYX(rotation);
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
        const float remaining = 1.0f - usedTicks / static_cast<float>(CrossbowChargeTicks(state.quickCharge));
        const bool pulling = state.projectile == CrossbowState::Projectile::None && usedTicks >= 0;
        const bool twoHanded = pulling && remaining > 0 && remaining < 1;
        glm::vec3 wrist = kWrist + glm::vec3(0, bob, 0);
        glm::vec3 rotation(0);
        glm::vec3 scale(1);
        CrossbowHandPose pose;
        if (twoHanded) {
            wrist = {-1, -5, 3.5f - 1.5f * remaining};
            rotation = {-20, -15, -30};
            scale.y = 1.15f - 0.15f * remaining;
            const glm::vec3 support(6.5f - 3.5f * remaining, ShoulderHeight(slim) - 3.8f, 7.25f + remaining);
            pose.supportArm = glm::translate(FirstPersonModel(left), support) *
                              attachable::EulerZYX({165, -60, 45}) *
                              glm::scale(glm::mat4(1), 0.4f * glm::vec3(left ? -1 : 1, -1, 1));
        }
        float shake = 0;
        if (pulling && usedTicks >= 10) {
            const float phase = glm::radians(static_cast<float>(std::fmod(life, 72.0)));
            shake = 0.1f * std::sin(1300 * phase) - 0.25f * std::sin(45 * phase);
        }
        pose.item = glm::translate(FirstPersonShoulder(attack, equip, left, slim), wrist) *
                    attachable::EulerZYX(rotation) * glm::scale(glm::mat4(1), scale) *
                    glm::translate(glm::mat4(1), BoundTo({13, 7 + shake, 2}, {})) *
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

    SpearMotion FirstPersonSpearMotion(const perlin::bedrock::SpearTiming& timing, float attack,
                                       float useTicks, bool jabInterrupted) {
        const SpearMotion jab = SampleSpear(timing, attack, -1);
        if (useTicks < 0)
            return jab;
        SpearMotion motion = SampleSpear(timing, 0, useTicks);
        motion.firstRoll += jab.firstRoll;
        constexpr float fadeTicks = 4;
        if (jabInterrupted && useTicks < fadeTicks) {
            const float raised = useTicks / fadeTicks;
            motion.firstPosition = glm::mix(jab.firstPosition, motion.firstPosition, raised);
            motion.firstRotation = glm::mix(jab.firstRotation, motion.firstRotation, raised);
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

    glm::vec3 ArmWalk(float distance, float strength, bool slim) {
        const float phase = -pi * std::fmod(distance, 2.0f);
        return glm::vec3(9.75f * strength * std::sin(phase),
                         22.0f - ShoulderHeight(slim) - 15 * strength * std::abs(std::cos(phase)), 0) *
               pixel;
    }

}
