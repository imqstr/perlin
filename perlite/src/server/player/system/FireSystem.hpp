#pragma once
#include "server/player/system/PlayerSystem.hpp"
#include "server/player/component/Effects.hpp"
#include "server/player/component/Fall.hpp"
#include "server/player/component/GameMode.hpp"
#include "server/player/component/Hits.hpp"
#include "server/player/component/LookChanged.hpp"
#include "server/player/component/OnFire.hpp"
#include "server/player/component/Surroundings.hpp"
#include "server/level/WorldClock.hpp"
#include "server/player/BlockTouch.hpp"

#include <algorithm>

namespace perlin::server::player {
    inline void catchFire(
        Query<Read<Surroundings>, Read<Effects>, ReadWrite<Fall>, ReadWrite<Hits>, Maybe<OnFire>> players,
        Change<OnFire> fires, Change<LookChanged> look) {
        for (const auto [player, around, effects, fall, hits] : players.each()) {
            const auto ignite = [&, player = player, &effects = effects](int ticks) {
                if (effects.Level(effect::FireResistance) > 0) {
                    return;
                }
                const OnFire* burning = players.find<OnFire>(player);
                if (!burning) {
                    look.put(player);
                }
                fires.put(player, {std::max(burning ? burning->ticks : 0, ticks)});
            };
            if (around.Touches(touch::Lava)) {
                ignite(300);
                hits.Add(4.0f, DamageCause::Lava);
                fall.distance = 0;
            } else if (around.Touches(touch::Fire) &&
                       !around.Touches(touch::Campfire | touch::SoulCampfire)) {
                ignite(160);
                hits.Add(1.0f, DamageCause::Fire);
            } else if (around.Touches(touch::SoulCampfire)) {
                hits.Add(2.0f, DamageCause::Fire);
            } else if (around.Touches(touch::Campfire)) {
                hits.Add(1.0f, DamageCause::Fire);
            }
        }
    }

    inline void putOutFire(Query<Read<OnFire>, Read<Surroundings>, Read<Effects>, Read<GameMode>> burning,
                           Change<OnFire> fires, Change<LookChanged> look) {
        for (const auto [player, fire, around, effects, mode] : burning.each()) {
            if (mode.Untouchable() || around.rainedOn || around.Touches(touch::Water | touch::Bubbles) ||
                effects.Level(effect::FireResistance) > 0 || fire.ticks <= 0) {
                fires.remove(player);
                look.put(player);
            }
        }
    }

    inline void burn(Query<ReadWrite<OnFire>, Read<Surroundings>, ReadWrite<Hits>> burning) {
        for (const auto [player, fire, around, hits] : burning.each()) {
            if (fire.ticks % 20 == 0 && !around.Touches(touch::Lava)) {
                hits.Add(1.0f, DamageCause::Burning);
            }
            fire.ticks--;
        }
    }
}
