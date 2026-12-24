#pragma once
#include "world/actor/access/Body.hpp"
#include "world/actor/access/Roster.hpp"
#include "world/actor/component/Components.hpp"

#include <entt/entity/registry.hpp>

namespace perlin::server::actor {
    constexpr double kItemWidth = 0.25;

    // Visits what can press a plate: its position, its width and whether it lives.
    template <class Visit> void eachStanding(const entt::registry& world, Visit&& visit) {
        const auto& roster = world.ctx().get<Roster>();
        eachOf(world, roster.actors, [&](entt::entity actor) {
            if (!world.any_of<Dying, Projectile, FishingHook>(actor) &&
                world.get<Health>(actor).current > 0) {
                visit(world.get<Position>(actor), bodyOf(world, actor).width, true);
            }
        });
        eachOf(world, roster.items, [&](entt::entity item) {
            visit(world.get<Position>(item), kItemWidth, false);
        });
    }
}
