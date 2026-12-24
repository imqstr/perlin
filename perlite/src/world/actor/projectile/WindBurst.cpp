#include "world/actor/projectile/WindBurst.hpp"

#include "network/session/Session.hpp"
#include "world/actor/access/Level.hpp"
#include "world/actor/access/Roster.hpp"
#include "world/actor/component/Landed.hpp"
#include "world/actor/component/Position.hpp"
#include "world/actor/projectile/ProjectileRules.hpp"

#include <cmath>

namespace perlin::server::actor {
    void pushPlayers(const Level& level, const Landed& at, const Position& origin, float height,
                     uint64_t shooter) {
        const bool pvp = level.rule("pvp");
        for (Session* player : level.players()) {
            if (player->Dead() || player->Spectator() ||
                std::hypot(player->X() - at.x, player->Z() - at.z) > projectile_rules::WindRadius ||
                (shooter < kFirstActorId && shooter != player->Id() && !pvp)) {
                continue;
            }
            double resistance = 0;
            for (const auto& armor : player->Inventory().armor) {
                resistance += KnockbackResistance(armor.networkId);
            }
            const auto impulse = projectile_rules::WindImpulse(
                player->X() - at.x, player->Y() - at.y, player->Z() - at.z,
                level.sees(origin, height, player->X(), player->Y(), player->Z()) ? 1.0 : 0.0, resistance);
            if (impulse[0] || impulse[1] || impulse[2]) {
                player->LaunchFromWind(impulse[0], impulse[1], impulse[2]);
            }
        }
    }
}
