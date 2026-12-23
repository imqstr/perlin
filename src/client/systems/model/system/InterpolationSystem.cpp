#include "client/systems/model/system/InterpolationSystem.hpp"

#include "client/systems/model/system/ProjectileFlight.hpp"
#include "util/Angles.hpp"

#include <algorithm>

namespace perlin::entity {
    namespace {
        void takeQueued(Interpolation& motion) {
            if (motion.target.forceCompletion && motion.target.steps != 0) {
                motion.queued->steps = std::max(motion.queued->steps, 2) - 1;
                return;
            }
            motion.target = *motion.queued;
            motion.target.forceCompletion = false;
            motion.queued.reset();
        }

        void step(Transform& transform, Interpolation::Target& target) {
            if (target.steps == 1) {
                transform = {target};
            } else {
                const double f = 1.0 / target.steps;
                transform.pos += (target.pos - transform.pos) * f;
                transform.pitch += math::WrapDegrees(target.pitch - transform.pitch) * static_cast<float>(f);
                transform.yaw += math::WrapDegrees(target.yaw - transform.yaw) * static_cast<float>(f);
                transform.headYaw +=
                    math::WrapDegrees(target.headYaw - transform.headYaw) * static_cast<float>(f);
            }
            target.steps--;
        }
    }

    void interpolate(Query<Read<Actor>, Read<Velocity>, ReadWrite<Transform>, ReadWrite<Interpolation>,
                           Without<Collected, DroppedItem, Falling>, Maybe<Projectile>>
                         moving,
                     Change<Interpolation> interpolations) {
        for (const auto [actor, e, velocity, transform, motion] : moving.each()) {
            const auto* projectile = moving.find<Projectile>(actor);
            if (e.isSelf || e.localOnly || (projectile && predicted(velocity, *projectile))) {
                continue;
            }
            if (motion.queued) {
                takeQueued(motion);
            }
            if (motion.target.steps > 0) {
                step(transform, motion.target);
            }
            if (motion.target.steps == 0 && !motion.queued) {
                interpolations.remove(actor);
            }
        }
    }

    void interpolateTo(entt::registry& world, entt::entity actor, const Interpolation::Target& target) {
        auto& motion = world.get_or_emplace<Interpolation>(actor);
        const bool finishFirst = motion.target.forceCompletion && motion.target.steps != 0;
        if (finishFirst && !target.forceCompletion) {
            motion.queued = target;
        } else {
            motion.target = target;
        }
    }
}
