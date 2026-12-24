#pragma once
#include "world/actor/system/System.hpp"

namespace perlin::server::actor {
    inline void catchFireInDaylight(
        Self<Read<Position>, Read<Definition>, Has<BurnsInDaylight>, Without<Burning, InWater, Baby>> self,
        Shared<Level> level, Combat combat) {
        constexpr int kSunFireTicks = 160;
        const auto [position, definition] = *self;
        const auto at = blockAt(position);
        if (level->day() && !level->server.weather.Raining() &&
            level->surfaceY(at.x, at.z) <= position.y + definition.def->height) {
            combat.ignite(self, kSunFireTicks);
        }
    }

    // Fire takes half a heart every second, until its time is over or water puts it out.
    inline void burn(Self<ReadWrite<Burning>, Read<Position>, Has<Creature>, Maybe<Dying>, Shape> self,
                     Change<Burning> fires, Shared<Level> level, Combat combat, EndTurn endTurn) {
        constexpr int kDamageEveryTicks = 20;
        const auto [burning, position] = *self;
        if (level->server.weather.WetAt(level->dimension, position.x, position.y,
                                        position.y + bodyOf(self, self).height, position.z)) {
            fires.remove(self);
            return;
        }
        if (burning.ticks % kDamageEveryTicks == 0) {
            combat.hurt(self, {1.0f, position.x, position.z, nullptr, 0.0f});
        }
        if (--burning.ticks <= 0) {
            fires.remove(self);
        }
        if (self.has<Dying>()) {
            endTurn();
        }
    }
}
