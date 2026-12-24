#pragma once
#include "world/actor/system/System.hpp"
#include "world/level/end/DragonFight.hpp"

#include <cmath>

namespace perlin::server::actor {
    // Ten seconds of rising and bursting, the experience in the last two and a half.
    inline void dieAsDragon(Self<ReadWrite<DragonDeath>, ReadWrite<Position>, ReadWrite<Rotation>,
                                 Read<ActorId>, Read<Definition>>
                                self,
                            Shared<Level> level, SharedWrite<Random> random, Spawner spawner, Combat combat,
                            EndTurn endTurn) {
        constexpr int kEndTicks = 200;
        const auto [death, position, rotation, id, definition] = *self;
        endTurn();
        auto& fight = level->server.fight;
        ++death.ticks;
        position.y += 0.1;
        rotation.yaw += 20.0f;
        rotation.headYaw = rotation.yaw;
        const int experience = fight.PreviouslyKilled() ? 500 : 12000;
        if (death.ticks == 1) {
            for (Session* player : level->players()) {
                player->PlaySoundTo("mob.enderdragon.death", position.x, position.y, position.z, 4.0f, 1.0f);
            }
        }
        if (death.ticks >= 180 && death.ticks <= kEndTicks) {
            for (Session* player : level->players()) {
                const double x = random->below(800) / 100.0 - 4.0, y = random->below(400) / 100.0 - 2.0,
                             z = random->below(800) / 100.0 - 4.0;
                player->SpawnParticle("minecraft:dragon_death_explosion_emitter", position.x + x,
                                      position.y + 2.0 + y, position.z + z);
            }
        }
        if (death.ticks > 150 && death.ticks % 5 == 0) {
            spawner.experience(position.x, position.y, position.z,
                               static_cast<int>(std::floor(experience * 0.08)));
        }
        if (death.ticks < kEndTicks) {
            return;
        }
        spawner.experience(position.x, position.y, position.z,
                           static_cast<int>(std::floor(experience * 0.2)));
        level->server.events.EntityDeath(id.value, definition.def->id, position.x, position.y, position.z,
                                         nullptr);
        combat.vanish(self);
        if (level->dimension == kEnd) {
            fight.DragonKilled(id.value);
        }
    }
}
