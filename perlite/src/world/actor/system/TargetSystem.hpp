#pragma once
#include "world/actor/system/System.hpp"

namespace perlin::server::actor {
    inline void spareOwner(Self<Read<Target>, Read<Tamed>, Thinking> self, Change<Target> targets) {
        const auto [target, tamed] = *self;
        if (target.player == tamed.owner) {
            targets.remove(self);
        }
    }

    inline void dropLostTarget(Self<Read<Target>, Has<Creature>, Thinking> self, Change<Target> targets,
                               Shared<Level> level) {
        const auto [target] = *self;
        const Session* player = level->player(target.player);
        if (!player || !attackable(*player)) {
            targets.remove(self);
        }
    }

    inline void
    chooseTarget(Self<Read<Hunts>, Read<Position>, Read<Age>, Without<Target>, Shape, Thinking> self,
                 Change<Target> targets, Shared<Level> level) {
        const auto [hunts, position, age] = *self;
        if (level->difficulty() <= 0 || age.ticks % 10 != 0) {
            return;
        }
        const float height = bodyOf(self, self).height;
        const Session* prey = level->nearest(position, hunts.range, [&](const Session& player) {
            return attackable(player) &&
                   (!hunts.mustSee || level->sees(position, height, player.X(), player.Y(), player.Z()));
        });
        if (prey) {
            targets.put(self, {prey->Id()});
        }
    }

    // A player out of sight for long enough is let go, unless the mob was hurt by them.
    inline void
    loseSight(Self<Read<Hunts>, ReadWrite<Target>, Read<Position>, Read<Age>, Shape, Thinking> self,
              Change<Target> targets, Shared<Level> level) {
        constexpr int kLookEveryTicks = 5;
        const auto [hunts, target, position, age] = *self;
        if (target.provoked || !hunts.mustSee || age.ticks % kLookEveryTicks != 0) {
            return;
        }
        const Session& player = *level->player(target.player);
        if (level->sees(position, bodyOf(self, self).height, player.X(), player.Y(), player.Z())) {
            target.unseenTicks = 0;
        } else if ((target.unseenTicks += kLookEveryTicks) >= hunts.forgetTicks) {
            targets.remove(self);
        }
    }
}
