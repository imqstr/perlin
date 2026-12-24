#pragma once
#include "world/actor/system/System.hpp"

namespace perlin::server::actor {
    inline void burnInDaylight(
        Self<ReadWrite<BurnsInDaylight>, Read<Position>, Read<Definition>, Maybe<InWater, Baby>> self,
        Change<Burning> burning, Shared<Level> level, Combat combat) {
        const auto [daylight, position, definition] = *self;
        const auto at = blockAt(position);
        const bool openSky = level->surfaceY(at.x, at.z) <= position.y + definition.def->height;
        const bool burns =
            level->day() && openSky && !level->server.Raining() && !self.has<InWater>() && !self.has<Baby>();
        burning.set(self, burns);
        if (burns && ++daylight.ticks % 20 == 0) {
            combat.hurt(self, 1.0f);
        }
    }
}
