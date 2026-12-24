#pragma once
#include "world/actor/system/System.hpp"

#include <algorithm>

namespace perlin::server::actor {
    inline void coolDownBreeding(Self<ReadWrite<BreedCooldown>> self, Change<BreedCooldown> cooldowns) {
        const auto [cooldown] = *self;
        if (--cooldown.ticks <= 0) {
            cooldowns.remove(self);
        }
    }

    inline void fallOutOfLove(Self<ReadWrite<InLove>> self, Change<InLove> love, Change<Courting> courting) {
        const auto [inLove] = *self;
        if (--inLove.ticks <= 0) {
            love.remove(self);
            courting.remove(self);
        }
    }

    // What an animal looks at in another one before the two have a baby.
    using MateTraits = Maybe<ActorId, Definition, Position, Dying, InLove, Baby, BreedCooldown, Panicking,
                             Sitting, Courting, Tamed, Color>;

    inline double distanceSquared(const Position& a, const Position& b) {
        return (a.x - b.x) * (a.x - b.x) + (a.y - b.y) * (a.y - b.y) + (a.z - b.z) * (a.z - b.z);
    }

    template <class Animal>
    bool mayMate(const Animal& self, entt::entity other, const Position& position, uint64_t id,
                 bool whileSitting, const Level& level) {
        if (other == self ||
            self.template find<Definition>(other)->def != self.template find<Definition>()->def ||
            self.template has<Dying>(other) || !self.template has<InLove>(other) ||
            self.template has<Baby>(other) || self.template has<BreedCooldown>(other) ||
            self.template has<Panicking>(other) || (self.template has<Sitting>(other) && !whileSitting)) {
            return false;
        }
        const auto* courting = self.template find<Courting>(other);
        const auto& there = *self.template find<Position>(other);
        return (!courting || courting->mate == id) && distanceSquared(position, there) <= 64 &&
               level.loaded(there.x, there.z);
    }

    inline void findMate(
        Self<Read<Breeds>, Read<Position>, Read<ActorId>, Read<InLove>, Without<Baby, Panicking>, MateTraits>
            self,
        Change<Courting> courting, Neighbours neighbours, Shared<Level> level, Shared<Roster> roster) {
        const auto [breeds, position, id, love] = *self;
        if (const auto* current = self.find<Courting>()) {
            const auto mate = roster->find(current->mate);
            if (mate != entt::null && mayMate(self, mate, position, id.value, breeds.whileSitting, *level)) {
                return;
            }
            if (mate != entt::null) {
                if (const auto* theirs = self.find<Courting>(mate); theirs && theirs->mate == id.value) {
                    courting.remove(mate);
                }
            }
            courting.remove(self);
        }
        entt::entity mate = entt::null;
        double nearest = 64;
        neighbours.around(position, [&](entt::entity other) {
            if (!mayMate(self, other, position, id.value, breeds.whileSitting, *level)) {
                return;
            }
            const double distance = distanceSquared(position, *self.find<Position>(other));
            if (distance < nearest) {
                nearest = distance;
                mate = other;
            }
        });
        if (mate != entt::null) {
            courting.put(self, {self.find<ActorId>(mate)->value});
            courting.put(mate, {id.value});
        }
    }

    inline void breed(Self<Read<Breeds>, Read<Position>, Read<ActorId>, Read<InLove>, Read<Definition>,
                           ReadWrite<Courting>, Without<Baby, Panicking>, MateTraits>
                          self,
                      Change<Courting> courting, Change<InLove> love, Change<BreedCooldown> cooldowns,
                      Shared<Level> level, Shared<Roster> roster, SharedWrite<Random> random,
                      Spawner spawner) {
        constexpr int kCourtingTicks = 60;
        const auto [breeds, position, id, inLove, definition, ours] = *self;
        const auto mate = roster->find(ours.mate);
        if (mate == entt::null || !mayMate(self, mate, position, id.value, breeds.whileSitting, *level) ||
            !self.has<Courting>(mate)) {
            return;
        }
        const Position there = *self.find<Position>(mate);
        if (distanceSquared(position, there) > 9) {
            ours.ticks = 0;
            return;
        }
        // One of the two counts the ticks, so that they have one baby.
        if (id.value > ours.mate || ++ours.ticks < kCourtingTicks) {
            return;
        }
        const double x = (position.x + there.x) * 0.5, y = std::max(position.y, there.y),
                     z = (position.z + there.z) * 0.5;
        const auto child = spawner.mob(definition.def->id, x, y, z);
        if (!child) {
            ours.ticks = 0;
            return;
        }
        child.emplace<Baby>();
        if (child.all_of<Woolly>()) {
            child.get<Color>() = *self.find<Color>(random->below(2) ? entt::entity(self) : mate);
        }
        if (const auto* tamed = self.find<Tamed>()) {
            child.emplace<Tamed>(*tamed);
            child.emplace_or_replace<Color>(14);
            if (breeds.tameHealth > 0) {
                child.get<Health>() = {breeds.tameHealth, breeds.tameHealth};
            }
        }
        for (const auto parent : {entt::entity(self), mate}) {
            love.remove(parent);
            courting.remove(parent);
            cooldowns.put(parent, {breeds.cooldown});
        }
        if (level->rule("domobloot")) {
            spawner.experience(x, y + 0.5, z, 1 + random->below(7));
        }
    }
}
