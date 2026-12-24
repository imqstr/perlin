#pragma once
#include "world/actor/system/System.hpp"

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
}
