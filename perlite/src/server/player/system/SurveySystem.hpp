#pragma once
#include "server/player/system/PlayerSystem.hpp"
#include "server/player/component/Client.hpp"
#include "server/player/component/Dead.hpp"
#include "server/player/component/GameMode.hpp"
#include "server/player/component/Hits.hpp"
#include "server/player/component/OnFire.hpp"
#include "server/player/component/Playing.hpp"
#include "server/player/component/Surroundings.hpp"
#include "network/session/Session.hpp"
#include "server/blocks/BlockWorld.hpp"
#include "server/level/Weather.hpp"
#include "server/level/WorldClock.hpp"
#include "server/player/BlockTouch.hpp"

#include <cmath>

namespace perlin::server::player {
    // Looks at the blocks around the players. The systems that hurt by them come after it.
    inline void
    surveyBlocks(Query<Read<Client>, Read<GameMode>, Has<Playing>, Without<Dead>, Maybe<OnFire>> players,
                 Shared<World> world, Change<Surroundings> surroundings) {
        surroundings.clear();
        for (const auto [player, client, mode] : players.each()) {
            const Session& s = *client.session;
            const int dimension = s.DimensionId();
            const double feet = s.Y() - Session::kEyeHeight;
            Surroundings around;
            around.underWorld = !s.ChangingDimension() && feet < RangeOf(dimension).minY - 64;
            if (!mode.Untouchable()) {
                const auto touch = [&](double y) {
                    const auto block = world->blocks.Read(BlockPos::Containing(dimension, s.X(), y, s.Z()));
                    return block ? world->touches[*block] : 0u;
                };
                around.feet = touch(feet + 0.1);
                around.body = touch(feet + 1.0);
                around.eyes = touch(s.Y());
                around.below = touch(feet - 0.2);
                around.rainedOn = players.has<OnFire>(player) && world->clock.tick % 20 == 0 &&
                                  world->weather.RainAt(dimension, s.X(), s.Y(), s.Z());
            }
            surroundings.put(player, around);
        }
    }

    inline void fallOutOfWorld(Query<Read<Surroundings>, ReadWrite<Hits>> players) {
        for (const auto [player, around, hits] : players.each()) {
            if (around.underWorld) {
                hits.Add(4.0f, DamageCause::Void);
            }
        }
    }
}
