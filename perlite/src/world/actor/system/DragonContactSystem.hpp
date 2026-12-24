#pragma once
#include "world/actor/system/System.hpp"
#include "world/actor/boss/DragonBody.hpp"

#include <algorithm>
#include <cmath>

namespace perlin::server::actor {
    // The head bites; the wings and the body knock players away, and hurt them in flight.
    inline void hitPlayersWithDragon(Self<Read<Dragon>, Read<Position>, Read<Rotation>, Maybe<Sitting>> self,
                                     Shared<Level> level) {
        const auto [dragon, position, rotation] = *self;
        if (dragon.flinchTicks > 0) {
            return;
        }
        const bool sits = self.has<Sitting>();
        const auto head = dragonHead(position, rotation);
        const double jaw = position.y + (sits ? 0.5 : 1.5);
        for (Session* player : level->players()) {
            if (!attackable(*player)) {
                continue;
            }
            const double feet = player->Y() - kEyeHeight;
            if (std::abs(player->X() - head.x) < 2.0 && std::abs(player->Z() - head.z) < 2.0 &&
                feet > jaw - 2.8 && feet < jaw + 1.5) {
                player->Damage(10.0f, Session::DamageCause::Mob, head.x, head.z, "minecraft:ender_dragon");
                continue;
            }
            const double dx = player->X() - position.x, dz = player->Z() - position.z;
            if (std::abs(dx) < 6.5 && std::abs(dz) < 6.5 && feet > position.y - 3.0 &&
                feet < position.y + 4.0) {
                const double distance = std::max(dx * dx + dz * dz, 0.1);
                player->SetVelocity(dx / distance * 4.0, 0.2, dz / distance * 4.0);
                if (!sits) {
                    player->Damage(5.0f, Session::DamageCause::Mob, position.x, position.z,
                                   "minecraft:ender_dragon");
                }
            }
        }
    }
}
