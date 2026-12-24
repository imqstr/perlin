#pragma once
#include "world/actor/system/BreedingSystem.hpp"
#include "world/actor/system/System.hpp"

#include <optional>

namespace perlin::server::actor {
    // The owner of a tame mob is an account; this finds the id it plays with at the moment.
    inline void findOwner(Self<ReadWrite<Tamed>> self, Shared<Level> level) {
        const auto [tamed] = *self;
        tamed.owner = 0;
        for (const Session* player : level->players()) {
            if (player->StorageId() == tamed.account) {
                tamed.owner = player->Id();
                return;
            }
        }
    }

    // An animal in love walks to its mate.
    inline void goToMate(Self<Read<Courting>, Read<Position>, Has<Creature>, Without<Decided, Target>,
                              Maybe<InLove, Dying, Position>, Thinking>
                             self,
                         Change<Goal> goals, Change<Patience> patience, Change<Decided> decided,
                         Shared<Roster> roster) {
        const auto [courting, position] = *self;
        const auto mate = roster->find(courting.mate);
        if (mate == entt::null || !self.has<InLove>(mate) || self.has<Dying>(mate)) {
            return;
        }
        const auto& there = *self.find<Position>(mate);
        if (distanceSquared(position, there) > 2.25) {
            goals.put(self, {there.x, there.y, there.z});
        } else {
            goals.remove(self);
        }
        patience.put(self, {20});
        decided.put(self);
    }

    // A tame mob starts to follow its owner from ten blocks away, up to two blocks.
    inline void followOwner(
        Self<Read<Tamed>, Read<Position>, Without<Decided, Target>, Maybe<Goal, Patience>, Thinking> self,
        Change<Goal> goals, Change<Patience> patience, Change<Decided> decided, Shared<Level> level) {
        const auto [tamed, position] = *self;
        const Session* owner = level->player(tamed.owner);
        if (!owner || owner->Dead()) {
            return;
        }
        const double dx = owner->X() - position.x, dz = owner->Z() - position.z;
        const auto* rest = self.find<Patience>();
        const bool following = self.has<Goal>() && rest && rest->ticks == 19;
        if (dx * dx + dz * dz > (following ? 4.0 : 100.0)) {
            goals.put(self, {owner->X(), owner->Y() - kEyeHeight, owner->Z()});
        } else {
            goals.remove(self);
        }
        patience.put(self, {20});
        decided.put(self);
    }

    inline void
    followParent(Self<Read<Baby>, Read<Breeds>, Read<Definition>, Read<Position>, Without<Decided, Target>,
                      Maybe<Baby, Dying, Definition, Position>, Thinking>
                     self,
                 Change<Goal> goals, Change<Patience> patience, Change<Decided> decided,
                 Neighbours neighbours) {
        const auto [baby, breeds, definition, position] = *self;
        std::optional<Position> parent;
        double nearest = 64;
        neighbours.around(position, [&](entt::entity other) {
            if (self.find<Definition>(other)->def != definition.def || self.has<Baby>(other) ||
                self.has<Dying>(other)) {
                return;
            }
            const auto& there = *self.find<Position>(other);
            if (const double distance = distanceSquared(position, there); distance < nearest) {
                nearest = distance;
                parent = there;
            }
        });
        if (!parent) {
            return;
        }
        if (nearest > 9) {
            goals.put(self, {parent->x, parent->y, parent->z});
        } else {
            goals.remove(self);
        }
        patience.put(self, {20});
        decided.put(self);
    }
}
