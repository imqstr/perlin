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
        void takeQueued(Actor& e) {
            if (e.lerp.forceCompletion && e.lerp.steps != 0) {
                e.queued.steps = std::max(e.queued.steps, 2) - 1;
                return;
            }
            e.lerp = e.queued;
            e.lerp.forceCompletion = false;
            e.hasQueued = false;
        }

        void step(Actor& e) {
            if (e.lerp.steps == 1) {
                e.pos = e.lerp.pos;
                e.pitch = e.lerp.pitch;
                e.yaw = e.lerp.yaw;
                e.headYaw = e.lerp.headYaw;
            } else {
                const double f = 1.0 / e.lerp.steps;
                e.pos += (e.lerp.pos - e.pos) * f;
                e.pitch += math::WrapDegrees(e.lerp.pitch - e.pitch) * static_cast<float>(f);
                e.yaw += math::WrapDegrees(e.lerp.yaw - e.yaw) * static_cast<float>(f);
                e.headYaw += math::WrapDegrees(e.lerp.headYaw - e.headYaw) * static_cast<float>(f);
            }
            e.lerp.steps--;
        }
    }

    void interpolate(entt::registry& world) {
        const auto actors = world.view<Actor>(entt::exclude<Collected, DroppedItem, Falling>);
        for (const auto [handle, e] : actors.each()) {
            const auto* projectile = world.try_get<Projectile>(handle);
            if (e.isSelf || e.localOnly || (projectile && predicted(e, *projectile))) {
                continue;
            }
            if (e.hasQueued) {
                takeQueued(e);
            }
            if (e.lerp.steps > 0) {
                step(e);
            }
        }
    }
}
