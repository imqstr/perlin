#include "world/actor/mob/MobComponents.hpp"

#include "world/actor/component/Components.hpp"
#include "world/actor/mob/AnimalRules.hpp"
#include "world/actor/mob/MobDef.hpp"
#include "world/actor/mob/MobRegistry.hpp"
#include "world/actor/mob/VanillaEntities.hpp"

#include <cstdint>
#include <string_view>

namespace perlin::server::actor {
    namespace {
        // Ticks a mob keeps looking for a player it has lost.
        constexpr int kForgetTicks = 60;

        void describeAnimal(entt::handle mob, const MobDef& def) {
            if (const auto* rules = animalRules(def)) {
                mob.emplace<Breeds>(rules->loveTicks, rules->breedCooldown, rules->allowSitting,
                                    rules->tameHealth);
                mob.emplace<Grows>(rules->growTicks);
            } else if (const auto* vanilla = VanillaEntities::Instance().Get(def.id);
                       vanilla && vanilla->animal.growTicks > 0) {
                mob.emplace<Grows>(vanilla->animal.growTicks);
            }
        }
    }

    void describeMob(entt::handle mob, const MobType& type) {
        const MobDef& def = type.def;
        const VanillaBrain& brain = type.brain;
        const auto is = [&](uint32_t flag) {
            return (def.flags & flag) != 0;
        };
        const auto give = [&]<class Component>(uint32_t flag, Component component) {
            if (is(flag)) {
                mob.emplace<Component>(component);
            }
        };
        mob.emplace<Creature>();
        give(mobflag::FireImmune, FireImmune{});
        if (is(mobflag::Dragon)) {
            mob.emplace<Dragon>();
            return;
        }
        const bool hostile = is(mobflag::Hostile), roams = is(mobflag::Fly | mobflag::Aquatic);
        mob.emplace<Pace>();
        mob.emplace<Melee>(brain.meleeReach, hostile ? brain.meleeSpeed : 1.4, brain.meleeCooldown);
        mob.emplace<Strolls>(brain.strollSpeed, brain.strollInterval > 0 ? brain.strollInterval
                                                : roams                  ? 40
                                                                         : 120);
        if (hostile && !is(mobflag::Unprovoked)) {
            mob.emplace<Hunts>(brain.playerRange > 0 ? brain.playerRange
                               : is(mobflag::Ranged) ? 16.0
                                                     : 24.0,
                               brain.forgetTicks >= 0 ? brain.forgetTicks
                               : def.forgetTicks > 0  ? def.forgetTicks
                                                      : kForgetTicks,
                               brain.mustSee);
        }
        if (*def.tempt) {
            mob.emplace<TemptedBy>(def.tempt);
        }
        give(mobflag::Hostile, Hostile{});
        give(mobflag::Neutral, Neutral{});
        give(mobflag::Panic, Timid{});
        give(mobflag::Fly, Flies{});
        give(mobflag::Aquatic, Swims{});
        give(mobflag::Burns, BurnsInDaylight{});
        give(mobflag::Spider, ClimbsWalls{});
        give(mobflag::Ranged, Bow{brain.ranged, brain.hardRanged});
        give(mobflag::Explodes,
             Explodes{def.explosionPower, brain.swellStart, brain.swellStop, brain.fuseTicks});
        give(mobflag::LaysEggs, LaysEggs{});
        give(mobflag::Woolly, Woolly{});
        give(mobflag::Milkable, Milkable{});
        give(mobflag::Mushrooms, Mooshroom{});
        give(mobflag::HurtBySnow, HurtBySnow{});
        if (std::string_view(def.families).contains("undead")) {
            mob.emplace<Undead>();
        }
        if (mob.any_of<Undead, ClimbsWalls>()) {
            mob.emplace<ResistsPoison>();
        }
        describeAnimal(mob, def);
    }
}
