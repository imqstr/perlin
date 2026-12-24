#pragma once
#include "server/player/system/PlayerSystem.hpp"
#include "server/player/component/Air.hpp"
#include "server/player/component/Effects.hpp"
#include "server/player/component/GameMode.hpp"
#include "server/player/component/Hits.hpp"
#include "server/player/component/LookChanged.hpp"
#include "server/player/component/Surroundings.hpp"
#include "server/player/BlockTouch.hpp"

#include <algorithm>

namespace perlin::server::player {
    inline void
    breathe(Query<ReadWrite<Air>, ReadWrite<Hits>, Read<Surroundings>, Read<Effects>, Read<GameMode>> players,
            Change<LookChanged> look) {
        for (const auto [player, air, hits, around, effects, mode] : players.each()) {
            const int before = air.ticks;
            if (mode.Untouchable()) {
                air.ticks = Air::kFull;
            } else if ((around.eyes & touch::Water) == 0 || effects.Level(effect::WaterBreathing) > 0) {
                air.ticks = std::min(Air::kFull, air.ticks + 4);
            } else if (--air.ticks <= -20) {
                air.ticks = 0;
                hits.Add(2.0f, DamageCause::Drowning);
            }
            if (air.ticks != before) {
                look.put(player);
            }
        }
    }
}
