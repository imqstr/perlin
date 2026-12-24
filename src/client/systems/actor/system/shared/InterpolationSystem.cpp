#include "client/systems/actor/system/shared/InterpolationSystem.hpp"

#include "client/systems/actor/system/shared/ProjectileFlight.hpp"
#include "util/Angles.hpp"

#include <algorithm>

namespace perlin::entity {
    namespace {
        constexpr int turnTicks = 3;

        void takeQueued(Interpolation& motion) {
            auto& next = *motion.queued;
            if (motion.target.forceCompletion && motion.target.steps != 0) {
                next.steps = std::max(next.steps, 2) - 1;
                return;
            }
            if (next.turnSteps > 0) {
                next.turnSteps = next.steps;
            } else {
                next = {{next.pos, motion.target.pitch, motion.target.yaw, motion.target.headYaw},
                        next.steps,
                        motion.target.turnSteps};
            }
            motion.target = next;
            motion.target.forceCompletion = false;
            motion.queued.reset();
        }

        void turn(float& angle, float target, int steps) {
            angle =
                steps == 1 ? target : angle + math::WrapDegrees(target - angle) / static_cast<float>(steps);
        }

        void step(Transform& transform, Interpolation::Target& target) {
            if (target.steps > 0) {
                transform.pos = target.steps == 1
                                    ? target.pos
                                    : transform.pos + (target.pos - transform.pos) * (1.0 / target.steps);
                --target.steps;
            }
            if (target.turnSteps > 0) {
                turn(transform.pitch, target.pitch, target.turnSteps);
                turn(transform.yaw, target.yaw, target.turnSteps);
                turn(transform.headYaw, target.headYaw, target.turnSteps);
                --target.turnSteps;
            }
        }
    }

    void interpolate(Query<Read<Velocity>, ReadWrite<Transform>, ReadWrite<Interpolation>,
                           Without<Collected, DroppedItem, Falling, LocalOnly, Self>, Maybe<Projectile>>
                         moving,
                     Change<Interpolation> interpolations) {
        for (const auto [actor, velocity, transform, motion] : moving.each()) {
            const auto* projectile = moving.find<Projectile>(actor);
            if (projectile && predicted(velocity, *projectile)) {
                continue;
            }
            step(transform, motion.target);
            if (motion.queued) {
                takeQueued(motion);
            }
            if (motion.target.steps == 0 && motion.target.turnSteps == 0) {
                interpolations.remove(actor);
            }
        }
    }

    void interpolateTo(entt::registry& world, entt::entity actor, const ActorPose& pose, int steps,
                       bool turnsAtOnce, bool forceCompletion) {
        const Interpolation::Target next{pose, steps, turnsAtOnce ? turnTicks : steps, forceCompletion};
        auto& motion = world.get_or_emplace<Interpolation>(actor);
        const bool finishFirst = motion.target.forceCompletion && motion.target.steps != 0;
        if (!finishFirst || forceCompletion) {
            motion = {next, std::nullopt};
            return;
        }
        motion.queued = next;
        if (turnsAtOnce) {
            motion.queued->turnSteps = 0;
            turnTo(world, actor, pose);
        }
    }

    void turnTo(entt::registry& world, entt::entity actor, const ActorPose& pose) {
        auto& target = world.get_or_emplace<Interpolation>(actor).target;
        target.pitch = pose.pitch;
        target.yaw = pose.yaw;
        target.headYaw = pose.headYaw;
        target.turnSteps = turnTicks;
    }
}
