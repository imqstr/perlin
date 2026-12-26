#include "client/systems/hand/JavaHandPose.hpp"

#include "client/systems/hand/PoseMath.hpp"
#include "client/systems/hand/SpearAnimation.hpp"
#include "client/systems/actor/ClassicVisuals.hpp"
#include "client/systems/sprites/ItemDisplay.hpp"

#include <algorithm>
#include <cmath>

namespace perlin::hand {
    namespace {
        glm::mat4 rotateAround(const glm::mat4& rotation, const glm::vec3& pivot) {
            return T(pivot.x, pivot.y, pivot.z) * rotation * T(-pivot.x, -pivot.y, -pivot.z);
        }

        glm::mat4 raised(const glm::mat4& m, const Motion& motion) {
            const float side = motion.right ? 1.0f : -1.0f;
            return m * T(side * 0.56f, -0.52f + motion.equip * -0.6f, -0.72f);
        }

        // Model display values of the 1.8.9 skull items.
        itemdisplay::Transform skullDisplay(bool thirdPerson) {
            itemdisplay::Transform t;
            t.present = true;
            t.rotation = thirdPerson ? glm::vec3(180.f, -45.f, 0.f) : glm::vec3(0.f, -180.f, 0.f);
            t.translation = thirdPerson ? glm::vec3(0.f, 1.f, -2.5f) : glm::vec3(0.f);
            t.scale = glm::vec3(thirdPerson ? .25f : .55f);
            return t;
        }

        struct Aim {
            glm::vec3 offset;
            float pitch, yaw;
            float push;
        };

        constexpr Aim aimOf(ItemKind weapon) {
            switch (weapon) {
            case ItemKind::Trident:
                return {{-0.5f, 0.7f, 0.1f}, -55.0f, 35.3f, 0.2f};
            case ItemKind::Crossbow:
                return {{-0.4785682f, -0.094387f, 0.05731531f}, -11.935f, 65.3f, 0.04f};
            default:
                return {{-0.2785682f, 0.18344387f, 0.15731531f}, -13.935f, 35.3f, 0.04f};
            }
        }
    }

    glm::mat4 javaArm(glm::mat4 m, const Motion& motion, bool slim, float scale) {
        const float f = motion.right ? 1.0f : -1.0f;
        const float swing = motion.swing;
        const float f1 = std::sqrt(swing);
        const float f2 = -0.3f * std::sin(f1 * kPi);
        const float f3 = 0.4f * std::sin(f1 * kPi * 2.0f);
        const float f4 = -0.4f * std::sin(swing * kPi);
        m = m * T(f * (f2 + 0.64000005f), f3 - 0.6f + motion.equip * -0.6f, f4 - 0.71999997f);
        m = m * Ry(f * 45.0f);
        const float f5 = std::sin(swing * swing * kPi);
        const float f6 = std::sin(f1 * kPi);
        m = m * Ry(f * f6 * 70.0f);
        m = m * Rz(f * f5 * -20.0f);
        m = m * T(f * -1.0f, 3.6f, 3.5f);
        m = m * Rz(f * 120.0f);
        m = m * Rx(200.0f);
        m = m * Ry(f * -135.0f);
        m = m * T(f * 5.6f, 0.0f, 0.0f);
        const float pivotY = slim ? 2.5f : 2.0f;
        return m * (T(f * -5.0f / 16.0f, pivotY / 16.0f, 0.0f) * Rz(f * 0.1f / kDeg) * S(1.0f / 16.0f) *
                    S(scale));
    }

    glm::mat4 javaItem(glm::mat4 m, const Motion& motion) {
        const float side = motion.right ? 1.0f : -1.0f;
        const float swing = motion.swing;
        const float sq = std::sqrt(swing);
        m = m * T(side * (-0.4f * std::sin(sq * kPi)), 0.2f * std::sin(sq * kPi * 2.0f),
                  -0.2f * std::sin(swing * kPi));
        m = raised(m, motion);
        const float f = std::sin(swing * swing * kPi);
        m = m * Ry(side * (45.0f + f * -20.0f));
        const float f1 = std::sin(sq * kPi);
        m = m * Rz(side * f1 * -20.0f);
        m = m * Rx(f1 * -80.0f);
        m = m * Ry(side * -45.0f);
        if (motion.pointsAhead && swing < 0.001f) {
            m = m * T(side * -0.641864f, 0.0f, 0.0f) * Ry(side * 10.0f);
        }
        return m;
    }

    glm::mat4 javaEating(glm::mat4 m, const Motion& motion, float eatTicks) {
        const float side = motion.right ? 1.0f : -1.0f;
        const float remaining = 32.0f - eatTicks + 1.0f;
        const float f0 = std::max(0.0f, remaining / 32.0f);
        if (f0 < 0.8f) {
            m = m * T(0.0f, std::fabs(std::cos(remaining / 4.0f * kPi) * 0.1f), 0.0f);
        }
        const float f3 = 1.0f - std::pow(f0, 27.0f);
        m = m * T(side * f3 * 0.6f, f3 * -0.5f, 0.0f) * Ry(side * f3 * 90.0f) * Rx(f3 * 10.0f) *
            Rz(side * f3 * 30.0f);
        return raised(m, motion);
    }

    glm::mat4 javaDrawing(glm::mat4 m, const Motion& motion, ItemKind weapon, float ticks, float fullTicks) {
        const float side = motion.right ? 1.0f : -1.0f;
        const Aim aim = aimOf(weapon);
        m = raised(m, motion);
        m = m * T(side * aim.offset.x, aim.offset.y, aim.offset.z) * Rx(aim.pitch) * Ry(side * aim.yaw) *
            Rz(side * -9.785f);
        float pull = ticks / fullTicks;
        if (weapon == ItemKind::Bow) {
            pull = (pull * pull + pull * 2.0f) / 3.0f;
        }
        pull = std::min(pull, 1.0f);
        if (pull > 0.1f) {
            const float shake = std::sin((ticks - 0.1f) * 1.3f) * (pull - 0.1f);
            m = m * T(0.0f, shake * 0.004f, 0.0f);
        }
        return m * T(0.0f, 0.0f, pull * aim.push) *
               glm::scale(glm::mat4(1.0f), glm::vec3(1.0f, 1.0f, 1.0f + pull * 0.2f)) * Ry(side * -45.0f);
    }

    glm::mat4 javaSpearUse(glm::mat4 m, const Motion& motion, std::string_view item, float ticks) {
        const auto u = spear::UseParams::Of(spear::Timing(item), ticks);
        const float invert = motion.right ? 1.0f : -1.0f;
        glm::mat4 use =
            T(invert * (u.raise * 0.15f + u.raiseEnd * -0.05f + u.sway * -0.1f + u.swaySlow * 0.005f),
              u.raise * -0.075f + u.raiseMiddle * 0.075f + u.swayFast * 0.01f,
              u.raiseStart * 0.05f + u.raiseEnd * -0.05f + u.swaySlow * 0.005f);
        use *= rotateAround(Rx(-65.0f * spear::InOutBack(u.raise) - 35.0f * u.lower + 100.0f * u.raiseBack -
                               0.5f * u.swayFast),
                            {0.0f, 0.1f, 0.0f});
        const float yaw =
            -invert * (-90.0f * spear::Progress(u.raise, 0.5f, 0.55f) + 90.0f * u.sway + 2.0f * u.swaySlow);
        use *= rotateAround(Ry(yaw), {invert * 0.15f, 0.0f, 0.0f});
        return raised(m, motion) * use;
    }

    glm::mat4 javaSpearAttack(glm::mat4 m, bool right, float attack) {
        const float invert = right ? 1.0f : -1.0f;
        const float start = spear::InOutSine(spear::Progress(attack, 0.0f, 0.05f));
        const float middle = spear::OutBack(spear::Progress(attack, 0.05f, 0.2f));
        const float end = spear::InOutExpo(spear::Progress(attack, 0.4f, 1.0f));
        return m * (T(invert * 0.1f * (start - middle), -0.075f * (start - end), 0.65f * (start - middle)) *
                    Rx(-70.0f * (start - end)) * T(0.0f, 0.0f, -0.25f * (end - middle)));
    }

    glm::mat4 java189Item(glm::mat4 m, const Motion& motion, const Java189Use& use) {
        const bool suppressSwing =
            use.bowTicks || use.eatRemaining || (use.swordRaised && !use.swingWhileBlocking);
        const float swing = suppressSwing ? 0.0f : std::clamp(motion.swing, 0.0f, 1.0f);
        if (use.eatRemaining) {
            const auto pose = entity::classic::Eating(*use.eatRemaining);
            m = m * T(0.0f, pose.bob, 0.0f) * T(pose.ease * 0.6f, -pose.ease * 0.5f, 0.0f) *
                Ry(pose.ease * 90.0f) * Rx(pose.ease * 10.0f) * Rz(pose.ease * 30.0f);
        }
        const float sq = std::sqrt(swing);
        m = m *
            T(-std::sin(sq * kPi) * 0.4f, std::sin(sq * kPi * 2.0f) * 0.2f, -std::sin(swing * kPi) * 0.2f);
        m = m * T(0.7f * 0.8f, -0.65f * 0.8f - motion.equip * 0.6f, -0.9f * 0.8f);
        m = m * Ry(45.0f);
        m = m * Ry(-std::sin(swing * swing * kPi) * 20.0f) * Rz(-std::sin(sq * kPi) * 20.0f) *
            Rx(-std::sin(sq * kPi) * 80.0f);
        m = m * S(0.4f);
        if (use.swordRaised) {
            m = m * T(-0.5f, 0.2f, 0.0f) * Ry(30.0f) * Rx(-80.0f) * Ry(60.0f);
        }
        if (use.bowTicks) {
            const float used = *use.bowTicks;
            m = m * Rz(-18.0f) * Ry(-12.0f) * Rx(-8.0f) * T(-0.9f, 0.2f, 0.0f);
            float pull = used / 20.0f;
            pull = std::min((pull * pull + pull * 2.0f) / 3.0f, 1.0f);
            if (pull > 0.1f) {
                m = m * T(0.0f, std::sin((used - 0.1f) * 1.3f) * 0.01f * (pull - 0.1f), 0.0f);
            }
            m = m * T(0.0f, 0.0f, pull * 0.1f) * Rz(-335.0f) * Ry(-50.0f) * T(0.0f, 0.5f, 0.0f) *
                glm::scale(glm::mat4(1.0f), glm::vec3(1.0f, 1.0f, 1.0f + pull * 0.2f)) *
                T(0.0f, -0.5f, 0.0f) * Ry(50.0f) * Rz(335.0f);
        }
        return m;
    }

    glm::mat4 java189ItemSpace(bool block) {
        if (block) {
            return Ry(90.0f) * T(-0.5f, -0.5f, -0.5f);
        }
        return T(0.0f, -0.3f, 0.0f) * S(1.5f) * Ry(50.0f) * Rz(335.0f) * T(-0.9375f, -0.0625f, 0.0f) *
               T(1.0f, 0.0f, 0.5f - 1.0f / 32.0f) * Ry(180.0f);
    }

    glm::mat4 java189Skull(glm::mat4 m, float scale) {
        return m * itemdisplay::Apply(skullDisplay(false), false) * S(scale) * T(-.5f, -.5f, -.5f);
    }

    glm::mat4 java189ThirdPerson(const ItemLook& look, bool block) {
        glm::mat4 m = T(-0.0625f, 0.4375f, 0.0625f);
        if (block) {
            return m * T(0.0f, 0.1875f, -0.3125f) * Rx(20.0f) * Ry(45.0f) *
                   glm::scale(glm::mat4(1.0f), glm::vec3(-0.375f, -0.375f, 0.375f));
        }
        const glm::mat4 flipped = glm::scale(glm::mat4(1.0f), glm::vec3(0.625f, -0.625f, 0.625f));
        if (look.kind == ItemKind::Bow) {
            return m * T(0.0f, 0.125f, 0.3125f) * Ry(-20.0f) * flipped * Rx(-100.0f) * Ry(45.0f);
        }
        if (look.tool) {
            if (look.rod) {
                m = m * Rz(180.0f) * T(0.0f, -0.125f, 0.0f);
            }
            return m * T(0.0f, 0.1875f, 0.0f) * flipped * Rx(-100.0f) * Ry(45.0f);
        }
        return m * T(0.25f, 0.1875f, -0.1875f) * S(0.375f) * Rz(60.0f) * Rx(-90.0f) * Rz(20.0f);
    }

    glm::mat4 java189ThirdPersonSkull() {
        return itemdisplay::Pose(skullDisplay(true), false);
    }

    glm::mat4 javaSpearThirdPersonUse(std::string_view item, float ticks, float swing, bool right) {
        const auto params = spear::UseParams::Of(spear::Timing(item), ticks);
        const float attack = spear::InQuad(spear::Progress(swing, 0.05f, 0.2f));
        const float retract = spear::InOutExpo(spear::Progress(swing, 0.4f, 1.0f));
        const float raiseModified = 1.0f - spear::OutBack(1.0f - params.raise);
        const float invert = right ? 1.0f : -1.0f;
        glm::mat4 m = T(0.0f, 0.0f, -spear::kForward * (raiseModified - params.raiseBack));
        const float pitch = 70.0f * (params.raise - params.raiseBack) - 40.0f * (attack - retract);
        m *= rotateAround(Rx(-pitch), {0.0f, -0.03125f, 0.125f});
        const float yaw = invert * 90.0f * (params.raise - params.sway + 3.0f * retract + attack);
        return m * rotateAround(Ry(yaw), {0.0f, 0.0f, 0.125f});
    }

    glm::mat4 javaSpearThirdPersonAttack(float swing) {
        const float attack = spear::InQuad(spear::Progress(swing, 0.05f, 0.2f));
        const float retract = spear::InOutExpo(spear::Progress(swing, 0.4f, 1.0f));
        return rotateAround(Rx(-70.0f * (attack - retract)), {0.0f, -0.125f, 0.125f}) *
               T(0.0f, spear::kForward * (attack - retract), 0.0f);
    }
}
