#pragma once
#include "world/actor/system/System.hpp"

#include <algorithm>

namespace perlin::server::actor {
    inline void recoverFromHurt(Self<ReadWrite<Invulnerable>, Maybe<Dragon>> self,
                                Change<Invulnerable> shields) {
        const auto [shield] = *self;
        shield.ticks -= self.has<Dragon>() ? 2 : 1;
        if (shield.ticks <= 0) {
            shields.remove(self);
        }
    }

    inline void forgetAttacker(Self<ReadWrite<LastAttacker>> self, Change<LastAttacker> attackers) {
        const auto [attacker] = *self;
        if (--attacker.ticks <= 0) {
            attackers.remove(self);
        }
    }

    // Regeneration, poison and wither on mobs. One that they kill does nothing more in this tick.
    inline void sufferEffects(Self<ReadWrite<Effects>, ReadWrite<Health>, Read<Position>, Maybe<Dying>> self,
                              Change<Effects> effects, Shared<Level> level, Combat combat, EndTurn endTurn) {
        constexpr int kRegeneration = 10, kPoison = 19, kWither = 20;
        const auto [current, health, position] = *self;
        for (auto it = current.active.begin(); it != current.active.end();) {
            const int id = it->first;
            auto& effect = it->second;
            const int base = id == kRegeneration ? 50 : id == kPoison ? 25 : 40;
            const int interval = std::max(1, base >> std::clamp(effect.amplifier, 0, 6));
            if (effect.ticks % interval == 0) {
                if (id == kRegeneration) {
                    health.current = std::min(health.max, health.current + 1);
                } else if (id == kWither || (id == kPoison && health.current > 1)) {
                    const float damage = id == kPoison ? std::min(1.0f, health.current - 1) : 1.0f;
                    combat.hurt(self, {damage, position.x, position.z, level->player(effect.shooter), 0.0f});
                }
            }
            if (self.has<Dying>()) {
                effects.remove(self);
                endTurn();
                return;
            }
            it = --effect.ticks <= 0 ? current.active.erase(it) : std::next(it);
        }
        if (current.active.empty()) {
            effects.remove(self);
        }
    }
}
