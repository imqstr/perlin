#pragma once
#include "world/actor/mob/MobDef.hpp"
#include "world/actor/projectile/Flight.hpp"

#include <entt/entity/handle.hpp>
#include <entt/entity/registry.hpp>

namespace perlin::server::actor {
    // What a projectile of this type is made of, apart from where it flies.
    const MobDef& projectileDef(ProjectileType type);
    void describeProjectile(entt::handle projectile, ProjectileType type);
}
