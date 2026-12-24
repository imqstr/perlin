#pragma once
#include "server/player/system/PlayerSystem.hpp"
#include "server/player/component/AttributesChanged.hpp"
#include "server/player/component/Client.hpp"
#include "server/player/component/Dead.hpp"
#include "server/player/component/Effects.hpp"
#include "server/player/component/Health.hpp"
#include "server/player/component/Hits.hpp"
#include "server/player/component/Playing.hpp"
#include "server/player/Healing.hpp"
#include "server/player/PlayerEffects.hpp"

#include <algorithm>
#include <vector>

namespace perlin::server::player {
    inline void tickEffects(
        Query<ReadWrite<Effects>, ReadWrite<Health>, ReadWrite<Hits>, Has<Playing>, Without<Dead>> players,
        Change<AttributesChanged> changed) {
        for (const auto [player, effects, health, hits] : players.each()) {
            for (auto& [id, running] : effects.active) {
                const auto every = [&](int interval) {
                    return running.ticks % std::max(1, interval >> running.amplifier) == 0;
                };
                if (id == effect::Regeneration && every(50) && Heal(health, effects, 1.0f)) {
                    changed.put(player);
                } else if ((id == effect::Poison && health.value > 1.0f && every(25)) ||
                           (id == effect::FatalPoison && every(25))) {
                    hits.Add(1.0f, DamageCause::Poison);
                } else if (id == effect::Wither && every(40)) {
                    hits.Add(1.0f, DamageCause::Wither);
                }
                running.ticks--;
            }
        }
    }

    inline void endEffects(Query<Read<Client>, Read<Effects>, Has<Playing>> players,
                           Shared<Actions> actions) {
        for (const auto [player, client, effects] : players.each()) {
            std::vector<int> over;
            for (const auto& [id, running] : effects.active) {
                if (running.ticks <= 0) {
                    over.push_back(id);
                }
            }
            for (const int id : over) {
                actions->effects.Remove(*client.session, id);
            }
        }
    }
}
