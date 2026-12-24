#pragma once
#include "util/Nbt.hpp"

#include <entt/entity/registry.hpp>

namespace perlin::server::actor {
    // The actors that stay in the world when nobody plays: persistent mobs and tridents to pick up.
    nbt::Value saveActors(const entt::registry& world);
    // Puts them back into an empty dimension. False, and no actors, when the save cannot be trusted.
    bool loadActors(entt::registry& world, const nbt::Value& saved);
}
