#pragma once
#include "client/systems/player/system/shared/MovementSystems.hpp"

#include <entt/entity/registry.hpp>
#include <span>

namespace perlin::movement {
    // Every lid pushes from where the one before it left the player.
    void pushByLids(entt::registry& actors, entt::entity player, const MovementSystems& systems,
                    std::span<const physics::ShulkerLid> lids);
}
