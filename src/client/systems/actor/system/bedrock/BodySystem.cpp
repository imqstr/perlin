#include "client/systems/actor/system/bedrock/BodySystem.hpp"

#include "util/Angles.hpp"

#include <algorithm>
#include <cmath>

namespace perlin::entity {
    namespace {
        constexpr float turnPerTick = 25.0f;
        constexpr float headReach = 75.0f;
        constexpr float glance = 15.0f;

        float turnTowards(float from, float to, float limit) {
            return from + std::clamp(math::WrapDegrees(to - from), -limit, limit);
        }

        void walk(const Actor& e, const BodyControl& control, const glm::dvec3& step, bool hurt,
                  MobMotion& motion) {
            if (e.Rides()) {
                motion.walkSpeed = motion.prevWalkSpeed = 0.0f;
                return;
            }
            const float effort = std::min(0.4f, glm::length(glm::vec2(step.x, step.z)) * 1.6f);
            motion.prevWalkSpeed = motion.walkSpeed;
            motion.walkSpeed =
                motion.walkSpeed * 0.6f + effort * (hurt || e.Has(control.hurriesWhile) ? 1.5f : 1.0f);
            motion.walkDistance += motion.walkSpeed;
        }

        // How far the head may turn away from a body that stands still.
        float reach(BodyControl& control, float headYaw, bool aims) {
            if (std::abs(math::WrapDegrees(headYaw - control.watchedHeadYaw)) > glance) {
                control.watch(headYaw);
                return headReach;
            }
            ++control.calmTicks;
            return aims ? 0.0f
                        : headReach * std::clamp(1.0f - static_cast<float>(control.calmTicks - 10) / 10.0f,
                                                 0.0f, 1.0f);
        }

        void turn(const Actor& e, const ActorPose& pose, const glm::dvec3& step, MobMotion& motion,
                  BodyControl& control) {
            const float body = motion.prevBodyYaw = motion.bodyYaw;
            const bool blocked = e.Has(flag::BodyRotationBlocked);
            const bool aligned = e.Has(flag::BodyRotationAxisAligned);
            float next;
            if (aligned || glm::dot(step, step) > 2.5e-7 || e.Has(flag::Leashed)) {
                next = turnTowards(body, pose.yaw, turnPerTick);
                control.watch(pose.headYaw);
            } else if (e.Has(flag::BodyRotationFollowsHead)) {
                next = turnTowards(pose.headYaw, body, turnPerTick);
                control.watch(pose.headYaw);
            } else {
                const bool aims = (e.flagsExtended & flag::FacingTargetToRangeAttack) != 0;
                next = turnTowards(pose.headYaw, body, reach(control, pose.headYaw, aims));
            }
            const bool held = blocked && (!aligned || std::fmod(body, 90.0f) == 0.0f);
            if (!e.Rides() && !held) {
                motion.bodyYaw = math::WrapDegrees(next);
            }
        }
    }

    void moveBody(const Actor& e, const ActorPose& pose, const PreviousTransform& previous, bool hurt,
                  MobMotion& motion, BodyControl& control) {
        const glm::dvec3 step = pose.pos - previous.prevPos;
        walk(e, control, step, hurt, motion);
        turn(e, pose, step, motion, control);
    }

    void countHurt(Query<ReadWrite<HurtTime>> hurt, Change<HurtTime> times) {
        for (const auto [actor, time] : hurt.each()) {
            if (--time.ticks <= 0) {
                times.remove(actor);
            }
        }
    }

    void moveBodies(Query<Read<Actor>, Read<Transform>, Read<PreviousTransform>, ReadWrite<MobMotion>,
                          ReadWrite<BodyControl>, Without<Driven>, Maybe<HurtTime>>
                        mobs,
                    Change<Driven> driven) {
        for (const auto [actor, e, transform, previous, motion, control] : mobs.each()) {
            moveBody(e, transform, previous, mobs.has<HurtTime>(actor), motion, control);
        }
        driven.clear();
    }
}
