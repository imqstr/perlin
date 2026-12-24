#pragma once
#include "server/player/system/PlayerSystem.hpp"
#include "server/player/component/AttributesChanged.hpp"
#include "server/player/component/Dead.hpp"
#include "server/player/component/Effects.hpp"
#include "server/player/component/Food.hpp"
#include "server/player/component/GameMode.hpp"
#include "server/player/component/Health.hpp"
#include "server/player/component/Hits.hpp"
#include "server/player/component/LookChanged.hpp"
#include "server/player/component/Playing.hpp"
#include "server/player/component/Sneaking.hpp"
#include "server/player/component/Sprinting.hpp"
#include "server/player/component/Swimming.hpp"
#include "network/session/GameplayRules.hpp"
#include "server/Config.hpp"
#include "server/level/GameRules.hpp"
#include "server/level/WorldClock.hpp"
#include "server/player/Healing.hpp"

#include <algorithm>

namespace perlin::server::player {
    inline void
    getHungry(Query<ReadWrite<Food>, Read<Effects>, Read<GameMode>, Has<Playing>, Without<Dead>> players,
              Shared<World> world, Change<AttributesChanged> changed) {
        const bool peaceful = world->config.difficulty == 0;
        for (const auto [player, food, effects, mode] : players.each()) {
            if (mode.Untouchable()) {
                continue;
            }
            Exhaust(food, 0.005f * static_cast<float>(effects.Level(effect::Hunger)));
            if (food.exhaustion <= 4.0f) {
                continue;
            }
            food.exhaustion -= 4.0f;
            if (food.saturation > 0) {
                food.saturation = std::max(0.0f, food.saturation - 1.0f);
            } else if (!peaceful) {
                food.level = std::max(0, food.level - 1);
            }
            changed.put(player);
        }
    }

    inline void recoverInPeace(
        Query<ReadWrite<Food>, ReadWrite<Health>, Read<Effects>, Read<GameMode>, Has<Playing>, Without<Dead>>
            players,
        Shared<World> world, Change<AttributesChanged> changed) {
        if (world->config.difficulty != 0) {
            return;
        }
        const bool heals = world->rules.Value("naturalregeneration") != 0 && world->clock.tick % 20 == 0;
        for (const auto [player, food, health, effects, mode] : players.each()) {
            if (mode.Untouchable()) {
                continue;
            }
            if (heals && Heal(health, effects, 1.0f)) {
                changed.put(player);
            }
            if (food.level < Food::kFull && world->clock.tick % 10 == 0) {
                food.level++;
                changed.put(player);
            }
        }
    }

    inline void healOrStarve(Query<ReadWrite<Food>, ReadWrite<Health>, ReadWrite<Hits>, Read<Effects>,
                                   Read<GameMode>, Has<Playing>, Without<Dead>>
                                 players,
                             Shared<World> world, Change<AttributesChanged> changed) {
        const int difficulty = world->config.difficulty;
        const bool regenerates = world->rules.Value("naturalregeneration") != 0;
        for (const auto [player, food, health, hits, effects, mode] : players.each()) {
            if (mode.Untouchable()) {
                continue;
            }
            const bool hurt = health.value < effects.MaxHealth();
            const auto heal = [&](float amount, float cost) {
                Heal(health, effects, amount);
                Exhaust(food, cost);
                changed.put(player);
            };
            if (regenerates && hurt && food.saturation > 0 && food.level >= Food::kFull) {
                if (++food.timer >= 10) {
                    const float spent = std::min(food.saturation, 6.0f);
                    heal(spent / 6.0f, spent);
                    food.timer = 0;
                }
            } else if (regenerates && hurt && food.level >= 18) {
                if (++food.timer >= 80) {
                    heal(1.0f, 6.0f);
                    food.timer = 0;
                }
            } else if (food.level <= 0) {
                if (++food.timer >= 80) {
                    if (health.value > 10.0f || difficulty == 3 || (health.value > 1.0f && difficulty == 2)) {
                        hits.Add(1.0f, DamageCause::Starving);
                    }
                    food.timer = 0;
                }
            } else {
                food.timer = 0;
            }
        }
    }

    inline void stopWearySprint(
        Query<Read<Food>, Read<GameMode>, Has<Sprinting>, Maybe<Dead, Sneaking, Swimming>> sprinters,
        Change<Sprinting> sprinting, Change<AttributesChanged> attributes, Change<LookChanged> look) {
        for (const auto [player, food, mode] : sprinters.each()) {
            if (!gameplay::CanSprint(food.level, mode.id, sprinters.has<Dead>(player),
                                     sprinters.has<Sneaking>(player), sprinters.has<Swimming>(player))) {
                sprinting.remove(player);
                attributes.put(player);
                look.put(player);
            }
        }
    }
}
