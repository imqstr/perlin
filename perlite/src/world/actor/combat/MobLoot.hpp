#pragma once
#include "network/session/Session.hpp"

#include <entt/entity/registry.hpp>

namespace perlin::server::actor {
    // Drops what a dead mob leaves behind, and its experience when a player killed it.
    void dropLoot(entt::registry& world, entt::entity mob, Session* killer);
}
