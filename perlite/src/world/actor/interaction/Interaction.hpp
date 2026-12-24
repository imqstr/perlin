#pragma once
#include "network/session/Session.hpp"

#include <cstdint>
#include <entt/entity/registry.hpp>

namespace perlin::server::actor {
    // A player uses the item in their hand on a mob. False when nothing came of it.
    bool interact(entt::registry& world, Session& by, uint64_t id);
}
