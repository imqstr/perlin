#pragma once
#include "server/player/system/PlayerSystem.hpp"
#include "server/player/component/Health.hpp"
#include "server/player/component/Playing.hpp"

#include <algorithm>

namespace perlin::server::player {
    inline void recoverFromHurt(Query<ReadWrite<Health>, Has<Playing>> players) {
        for (const auto [player, health] : players.each()) {
            health.invulnerable = std::max(0, health.invulnerable - 1);
        }
    }
}
