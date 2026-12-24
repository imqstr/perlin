#pragma once
#include "world/actor/system/System.hpp"

#include <algorithm>
#include <cmath>

namespace perlin::server::actor {
    inline void countDragonTicks(Self<ReadWrite<Dragon>> self) {
        const auto [dragon] = *self;
        dragon.flinchTicks = std::max(0, dragon.flinchTicks - 2);
        ++dragon.ticks;
    }

    // A point every half second from the crystal that heals the dragon.
    inline void healFromCrystal(
        Self<Read<CrystalHealing>, ReadWrite<Health>, Read<Position>, Read<Age>, Maybe<Dying>> self,
        Change<CrystalHealing> healing, Change<Beam> beams, Shared<Roster> roster) {
        const auto [source, health, position, age] = *self;
        const auto crystal = roster->find(source.crystal);
        if (crystal == entt::null || self.has<Dying>(crystal)) {
            healing.remove(self);
        } else if (age.ticks % 10 == 0) {
            health.current = std::min(health.max, health.current + 1.0f);
            const auto at = blockAt(position);
            beams.put(crystal, {at.x, at.y, at.z});
        }
    }

    // The nearest crystal within 32 blocks heals the dragon.
    inline void chooseCrystal(
        Self<Read<Dragon>, Read<Position>, Maybe<CrystalHealing, EndCrystal, Dying, Position, ActorId>> self,
        Change<CrystalHealing> healing, Change<Beam> beams, SharedWrite<Random> random, Neighbours neighbours,
        Shared<Roster> roster) {
        const auto [dragon, position] = *self;
        if (!random->oneIn(10)) {
            return;
        }
        uint64_t nearest = 0;
        double nearestDistance = std::numeric_limits<double>::max();
        neighbours.within(position.x, position.z, 32.0, [&](entt::entity crystal) {
            const auto& there = *self.find<Position>(crystal);
            const double dx = there.x - position.x, dy = there.y - position.y, dz = there.z - position.z;
            if (!self.has<EndCrystal>(crystal) || self.has<Dying>(crystal) || std::abs(dx) > 32 + 6.5 ||
                std::abs(dz) > 32 + 6.5 || std::abs(dy) > 32 + 4) {
                return;
            }
            if (const double distance = dx * dx + dy * dy + dz * dz; distance < nearestDistance) {
                nearestDistance = distance;
                nearest = self.find<ActorId>(crystal)->value;
            }
        });
        const auto* current = self.find<CrystalHealing>();
        if (nearest == (current ? current->crystal : 0)) {
            return;
        }
        if (current) {
            if (const auto old = roster->find(current->crystal); old != entt::null) {
                beams.remove(old);
            }
            healing.remove(self);
        }
        if (nearest) {
            healing.put(self, {nearest});
        }
    }
}
