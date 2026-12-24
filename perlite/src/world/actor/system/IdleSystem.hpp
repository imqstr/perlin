#pragma once
#include "world/actor/system/System.hpp"

#include <cmath>
#include <numbers>

namespace perlin::server::actor {
    inline void rest(Self<ReadWrite<Velocity>, Has<Creature>, Without<Target>,
                          Maybe<Sitting, Tamed, Grazing, Panicking>, Thinking>
                         self,
                     Change<Panicking> panics, Change<Goal> goals, Change<GroundPath> paths,
                     Change<Decided> decided) {
        const auto [velocity] = *self;
        const bool sits = self.has<Sitting>();
        if (sits && self.has<Tamed>()) {
            panics.remove(self);
        }
        if (self.has<Panicking>() || !(sits || self.has<Grazing>())) {
            return;
        }
        goals.remove(self);
        paths.remove(self);
        velocity.x = velocity.z = 0;
        decided.put(self);
    }

    inline void stroll(Self<Read<Strolls>, Read<Position>, Without<Decided, Target>,
                            Maybe<Goal, Patience, Flies, Swims>, Thinking>
                           self,
                       Change<Goal> goals, Change<Patience> patience, SharedWrite<Random> random) {
        const auto [strolls, position] = *self;
        if (self.has<Goal>() && self.has<Patience>()) {
            return;
        }
        goals.remove(self);
        if (!random->oneIn(strolls.interval)) {
            return;
        }
        const double angle = random->between(0, 2 * std::numbers::pi);
        const double distance = 3 + random->below(8);
        const bool changesHeight = self.has<Flies>() || self.has<Swims>();
        const double y = position.y + (changesHeight ? random->below(7) - 3 : 0);
        goals.put(self,
                  {position.x + std::cos(angle) * distance, y, position.z + std::sin(angle) * distance});
        patience.put(self, {120});
    }

    // Now and then a mob that stands around looks at a player.
    inline void glanceAtPlayer(Self<ReadWrite<Rotation>, Read<Position>, Read<Age>, Has<Creature>,
                                    Without<Goal, Decided, Target>, Thinking>
                                   self,
                               Shared<Level> level, SharedWrite<Random> random) {
        const auto [rotation, position, age] = *self;
        if (age.ticks % 40 != 0) {
            return;
        }
        const Session* player = level->nearest(position, 8.0);
        if (player && random->oneIn(3)) {
            rotation.headYaw = static_cast<float>(
                std::atan2(-(player->X() - position.x), player->Z() - position.z) * 180.0 / std::numbers::pi);
        }
    }

    inline void losePatience(Self<ReadWrite<Patience>, Thinking> self, Change<Patience> patience) {
        const auto [rest] = *self;
        if (--rest.ticks <= 0) {
            patience.remove(self);
        }
    }
}
