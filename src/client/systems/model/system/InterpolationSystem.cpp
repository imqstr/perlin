#include "client/systems/model/system/InterpolationSystem.hpp"

#include "client/systems/model/component/Actor.hpp"
#include "client/systems/model/component/Collected.hpp"
#include "client/systems/model/component/DroppedItem.hpp"
#include "client/systems/model/component/Falling.hpp"
#include "client/systems/model/component/Projectile.hpp"
#include "client/systems/model/system/ProjectileSystem.hpp"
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

        void step(Actor& e, Interpolation::Target& target) {
            if (target.steps == 1) {
                e.pos = target.pos;
                e.pitch = target.pitch;
                e.yaw = target.yaw;
                e.headYaw = target.headYaw;
            } else {
                const double f = 1.0 / target.steps;
                e.pos += (target.pos - e.pos) * f;
                e.pitch += math::WrapDegrees(target.pitch - e.pitch) * static_cast<float>(f);
                e.yaw += math::WrapDegrees(target.yaw - e.yaw) * static_cast<float>(f);
                e.headYaw += math::WrapDegrees(target.headYaw - e.headYaw) * static_cast<float>(f);
            }
            target.steps--;
        }
    }

    void interpolate(entt::registry& world) {
        const auto actors = world.view<Actor, Interpolation>(entt::exclude<Collected, DroppedItem, Falling>);
        for (const auto [handle, e, motion] : actors.each()) {
            const auto* projectile = world.try_get<Projectile>(handle);
            if (e.isSelf || e.localOnly || (projectile && predicted(e, *projectile))) {
                continue;
            }
            if (motion.queued) {
                takeQueued(motion);
            }
            if (motion.target.steps > 0) {
                step(e, motion.target);
            }
            if (motion.target.steps == 0 && !motion.queued) {
                world.remove<Interpolation>(handle);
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
