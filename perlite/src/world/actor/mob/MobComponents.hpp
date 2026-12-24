#pragma once
#include "world/actor/mob/MobRegistry.hpp"

#include <entt/entity/handle.hpp>
#include <entt/entity/registry.hpp>

namespace perlin::server::actor {
    // Gives a mob the components that its definition stands for.
    void describeMob(entt::handle mob, const MobType& type);
}
