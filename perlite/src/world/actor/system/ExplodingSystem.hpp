#pragma once
#include "world/actor/system/System.hpp"
#include "world/actor/combat/Blasts.hpp"

#include <cmath>

namespace perlin::server::actor {
    // Lights the fuse next to the player, and puts it out when they get away.
    inline void
    swell(Self<Read<Explodes>, Read<Target>, Read<Position>, Without<Decided>, Maybe<Fuse>, Shape, Thinking>
              self,
          Change<Fuse> fuses, Change<Goal> goals, Shared<Level> level) {
        const auto [explodes, target, position] = *self;
        const Session& player = *level->player(target.player);
        const double dx = player.X() - position.x, dy = (player.Y() - kEyeHeight) - position.y,
                     dz = player.Z() - position.z;
        const double distance = std::hypot(std::sqrt(dx * dx + dz * dz), dy);
        const bool lit = self.has<Fuse>();
        if (distance < (lit ? explodes.swellStop : explodes.swellStart) &&
            level->sees(position, bodyOf(self, self).height, player.X(), player.Y(), player.Z())) {
            fuses.set(self, true);
            goals.remove(self);
        } else {
            fuses.remove(self);
        }
    }

    inline void putOutFuse(Self<Read<Fuse>, Read<Explodes>, Without<Target>, Thinking> self,
                           Change<Fuse> fuses) {
        fuses.remove(self);
    }

    inline void
    explodeMobs(Self<ReadWrite<Fuse>, Read<Explodes>, Read<Position>, Read<ActorId>, Thinking> self,
                Shared<Level> level, Blasts blasts, Combat combat, EndTurn endTurn) {
        const auto [fuse, explodes, position, id] = *self;
        if (++fuse.ticks < explodes.fuseTicks) {
            return;
        }
        blasts.explode(position.x, position.y + 0.5, position.z, explodes.power, id.value,
                       level->rule("mobgriefing"));
        combat.vanish(self);
        endTurn();
    }
}
