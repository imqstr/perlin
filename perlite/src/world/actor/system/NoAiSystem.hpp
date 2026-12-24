#pragma once
#include "world/actor/system/System.hpp"

namespace perlin::server::actor {
    // Without its own decisions a mob still falls, swims, burns and gets pushed.
    inline void standStill(Self<Has<NoAi>> self, Change<Goal> goals, Change<Target> targets,
                           Change<Fuse> fuses) {
        goals.remove(self);
        targets.remove(self);
        fuses.remove(self);
    }
}
