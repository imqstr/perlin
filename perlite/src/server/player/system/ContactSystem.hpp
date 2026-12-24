#pragma once
#include "server/player/system/PlayerSystem.hpp"
#include "server/player/component/Effects.hpp"
#include "server/player/component/Fall.hpp"
#include "server/player/component/Hits.hpp"
#include "server/player/component/Sneaking.hpp"
#include "server/player/component/Stride.hpp"
#include "server/player/component/Surroundings.hpp"
#include "server/level/WorldClock.hpp"
#include "server/player/BlockTouch.hpp"

namespace perlin::server::player {
    inline void touchBlocks(
        Query<Read<Surroundings>, Read<Effects>, Read<Fall>, Read<Stride>, ReadWrite<Hits>, Maybe<Sneaking>>
            players) {
        for (const auto [player, around, effects, fall, stride, hits] : players.each()) {
            if (around.Touches(touch::Cactus)) {
                hits.Add(1.0f, DamageCause::Cactus);
            }
            if (around.Touches(touch::BerryBush) && stride.length > 0.003) {
                hits.Add(1.0f, DamageCause::BerryBush);
            }
            if ((around.below & touch::Magma) != 0 && fall.onGround && !players.has<Sneaking>(player) &&
                effects.Level(effect::FireResistance) == 0) {
                hits.Add(1.0f, DamageCause::Magma);
            }
        }
    }

    inline void suffocate(Query<Read<Surroundings>, ReadWrite<Hits>> players, Shared<World> world) {
        if (world->clock.tick % 10 != 0) {
            return;
        }
        for (const auto [player, around, hits] : players.each()) {
            if ((around.eyes & touch::Suffocates) != 0) {
                hits.Add(1.0f, DamageCause::Suffocation);
            }
        }
    }
}
