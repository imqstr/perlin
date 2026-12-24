#include "world/actor/combat/Combat.hpp"

#include "network/session/Session.hpp"
#include "world/actor/access/Level.hpp"
#include "world/actor/access/Outbox.hpp"
#include "world/actor/access/Random.hpp"
#include "world/actor/access/Roster.hpp"
#include "world/actor/boss/DragonBody.hpp"
#include "world/actor/boss/DragonPhase.hpp"
#include "world/actor/combat/Blasts.hpp"
#include "world/actor/combat/MobLoot.hpp"
#include "world/actor/component/Components.hpp"
#include "world/actor/mob/MobDef.hpp"
#include "world/actor/spawn/Spawner.hpp"
#include "world/level/end/DragonFight.hpp"

#include <algorithm>
#include <cmath>
#include <string>

namespace perlin::server::actor {
    bool Combat::hurt(entt::entity actor, float damage) const {
        const auto& position = world->get<Position>(actor);
        return hurt(actor, {.damage = damage, .fromX = position.x, .fromZ = position.z});
    }

    float Combat::dealt(entt::entity actor, float damage) const {
        constexpr int kInvulnerableTicks = 20;
        if (auto* shield = world->try_get<Invulnerable>(actor); shield && shield->ticks > 10) {
            const float rest = damage - shield->lastDamage;
            shield->lastDamage = std::max(shield->lastDamage, damage);
            return rest;
        }
        world->emplace_or_replace<Invulnerable>(actor, kInvulnerableTicks, damage);
        return damage;
    }

    bool Combat::hurt(entt::entity actor, const Blow& blow) const {
        if (world->all_of<Dying>(actor)) {
            return false;
        }
        if (world->all_of<EndCrystal>(actor)) {
            destroyCrystal(actor, blow.by);
            return true;
        }
        if (!world->all_of<Creature>(actor) || blow.damage <= 0) {
            return false;
        }
        if (world->all_of<Dragon>(actor)) {
            hurtDragon(actor, blow);
            return true;
        }
        const auto& level = world->ctx().get<Level>();
        const uint64_t id = world->get<ActorId>(actor).value;
        const MobDef& def = *world->get<Definition>(actor).def;
        float damage = blow.damage;
        if (level.server.events.EntityDamage(id, def.id, damage, blow.by) || damage <= 0 ||
            !world->valid(actor)) {
            return false;
        }
        damage = dealt(actor, damage);
        if (damage <= 0) {
            return false;
        }
        auto& health = world->get<Health>(actor);
        health.current -= damage;
        if (blow.by) {
            world->emplace_or_replace<LastAttacker>(actor, blow.by->Id(), 100);
        }
        if (blow.knockback > 0) {
            const auto& position = world->get<Position>(actor);
            auto& velocity = world->get<Velocity>(actor);
            const double dx = position.x - blow.fromX, dz = position.z - blow.fromZ;
            const double length = std::max(0.01, std::sqrt(dx * dx + dz * dz));
            velocity.x = velocity.x * 0.5 + dx / length * blow.knockback;
            velocity.z = velocity.z * 0.5 + dz / length * blow.knockback;
            if (world->all_of<OnGround>(actor)) {
                velocity.y = std::min(0.4, 0.36 * blow.knockback / 0.4 + 0.04);
            }
        }
        if (world->all_of<Timid>(actor)) {
            world->emplace_or_replace<Panicking>(actor, 60 + world->ctx().get<Random>().below(40));
        }
        const auto* tamed = world->try_get<Tamed>(actor);
        if (blow.by && (!tamed || tamed->account != blow.by->StorageId()) &&
            world->any_of<Neutral, Hostile>(actor)) {
            world->emplace_or_replace<Target>(actor, blow.by->Id(), 0, true);
        }
        world->ctx().get<Outbox>().events.push_back({id, 2});
        world->emplace_or_replace<Pushed>(actor);
        if (health.current <= 0) {
            die(actor, blow.by);
        } else if (tamed) {
            world->emplace_or_replace<HealthChanged>(actor);
        }
        return true;
    }

    void Combat::hurtDragon(entt::entity actor, const Blow& blow) const {
        if (world->all_of<DragonDeath>(actor)) {
            return;
        }
        const auto& level = world->ctx().get<Level>();
        const uint64_t id = world->get<ActorId>(actor).value;
        float damage = blow.damage;
        if (level.server.events.EntityDamage(id, world->get<Definition>(actor).def->id, damage, blow.by) ||
            damage <= 0 || !world->valid(actor)) {
            return;
        }
        // Only its head takes the full blow; the body and wings take a quarter (plus one).
        const auto& position = world->get<Position>(actor);
        const auto head = dragonHead(position, world->get<Rotation>(actor));
        if (std::hypot(blow.fromX - head.x, blow.fromZ - head.z) >
            std::hypot(blow.fromX - position.x, blow.fromZ - position.z)) {
            damage = damage / 4.0f + std::min(damage, 1.0f);
        }
        const auto* shield = world->try_get<Invulnerable>(actor);
        const bool flinches = !shield || shield->ticks <= 10;
        damage = dealt(actor, damage);
        if (damage <= 0) {
            return;
        }
        auto& dragon = world->get<Dragon>(actor);
        auto& health = world->get<Health>(actor);
        if (flinches) {
            dragon.flinchTicks = 10;
        }
        health.current -= damage;
        if (blow.by) {
            world->emplace_or_replace<LastAttacker>(actor, blow.by->Id(), 100);
        }
        auto& events = world->ctx().get<Outbox>().events;
        events.push_back({id, 2});
        if (world->all_of<Sitting>(actor)) {
            dragon.damageWhileSitting += damage;
            if (dragon.damageWhileSitting > 0.25f * health.max) {
                dragon.damageWhileSitting = 0;
                dragon.phase = DragonPhase::TakingOff;
                dragon.ticks = 0;
                world->remove<Sitting>(actor);
            }
        }
        if (health.current <= 0) {
            health.current = 1;
            world->emplace<DragonDeath>(actor);
            world->remove<Sitting>(actor);
            world->get<Velocity>(actor) = {};
            events.push_back({id, 37});
        }
    }

    void Combat::ignite(entt::entity mob, int ticks) const {
        if (!world->all_of<FireImmune>(mob)) {
            auto& burning = world->get_or_emplace<Burning>(mob);
            burning.ticks = std::max(burning.ticks, ticks);
        }
    }

    bool Combat::attack(Session& by, uint64_t id, float damage, float knockback) const {
        const auto actor = world->ctx().get<Roster>().find(id);
        if (actor == entt::null || !world->any_of<Creature, EndCrystal>(actor)) {
            return false;
        }
        const auto& position = world->get<Position>(actor);
        const double dx = position.x - by.X(), dz = position.z - by.Z(),
                     dy = position.y - (by.Y() - kEyeHeight);
        // The dragon is big: its reach is measured to the edge of its body.
        const double reach = world->all_of<Dragon>(actor) ? 7.0 + 8.0 : 7.0;
        if (dx * dx + dy * dy + dz * dz > reach * reach) {
            return false;
        }
        return hurt(actor, {damage, by.X(), by.Z(), &by, knockback});
    }

    int Combat::killAll(const std::string& type) const {
        int killed = 0;
        eachOf(*world, world->ctx().get<Roster>().actors, [&](entt::entity actor) {
            const std::string_view id = world->get<Definition>(actor).def->id;
            if (world->all_of<Creature>(actor) && !world->all_of<Dying>(actor) &&
                (type.empty() || type == id || "minecraft:" + type == id)) {
                die(actor, nullptr);
                ++killed;
            }
        });
        return killed;
    }

    void Combat::vanish(entt::entity actor) const {
        constexpr int kAlmostOver = 19;
        world->get<Health>(actor).current = 0;
        world->emplace_or_replace<Dying>(actor, kAlmostOver);
        world->emplace_or_replace<Hidden>(actor);
        if (world->remove<Shown>(actor)) {
            world->ctx().get<Outbox>().gone.push_back(world->get<ActorId>(actor).value);
        }
    }

    void Combat::destroyCrystal(entt::entity crystal, Session* by) const {
        if (world->all_of<Dying>(crystal)) {
            return;
        }
        vanish(crystal);
        const uint64_t id = world->get<ActorId>(crystal).value;
        // A crystal blown up next to the dragon healing from it hurts the dragon; its attacker is
        // who the dragon goes after.
        eachOf(*world, world->ctx().get<Roster>().actors, [&](entt::entity actor) {
            const auto* healing = world->try_get<CrystalHealing>(actor);
            if (!healing || healing->crystal != id || world->all_of<Dying>(actor)) {
                return;
            }
            world->remove<CrystalHealing>(actor);
            const auto& position = world->get<Position>(actor);
            hurtDragon(actor, {.damage = 10.0f, .fromX = position.x, .fromZ = position.z});
            auto& dragon = world->get<Dragon>(actor);
            if (by && !by->Creative() && dragon.phase == DragonPhase::Holding &&
                !world->all_of<DragonDeath>(actor)) {
                dragon.phase = DragonPhase::Strafing;
                dragon.ticks = dragon.flames = 0;
                world->emplace_or_replace<Target>(actor, by->Id());
            }
        });
        const auto& level = world->ctx().get<Level>();
        if (level.dimension == kEnd) {
            level.server.fight.CrystalDestroyed(id);
        }
        const auto& position = world->get<Position>(crystal);
        Blasts(*world).queue(position.x, position.y, position.z, 6.0f, id, true);
    }

    void Combat::split(entt::entity slime) const {
        const auto* size = world->try_get<SizeClass>(slime);
        if (!size || size->index <= 0) {
            return;
        }
        const Spawner spawner(*world);
        const int smaller = size->index - 1, count = 2 + world->ctx().get<Random>().below(3);
        const float quarter = size->width / 4.0f;
        const Position at = world->get<Position>(slime);
        const std::string type = world->get<Definition>(slime).def->id;
        const bool persistent = world->all_of<Persistent>(slime);
        for (int i = 0; i < count; ++i) {
            const double x = at.x + ((i % 2) - 0.5) * quarter, z = at.z + ((i / 2) - 0.5) * quarter;
            if (const auto child = spawner.mob(type, x, at.y + 0.5, z, persistent)) {
                spawner.resize(child, smaller);
            }
        }
    }

    void Combat::die(entt::entity actor, Session* killer) const {
        world->emplace_or_replace<Dying>(actor);
        world->get<Health>(actor).current = 0;
        const uint64_t id = world->get<ActorId>(actor).value;
        world->ctx().get<Outbox>().events.push_back({id, 3});
        if (!world->all_of<Creature>(actor)) {
            return;
        }
        const auto& level = world->ctx().get<Level>();
        if (const auto* last = world->try_get<LastAttacker>(actor); last && !killer) {
            killer = level.player(last->player);
        }
        if (killer && killer->DimensionId() != level.dimension) {
            killer = nullptr;
        }
        const auto& position = world->get<Position>(actor);
        level.server.events.EntityDeath(id, world->get<Definition>(actor).def->id, position.x, position.y,
                                        position.z, killer);
        if (world->valid(actor)) {
            split(actor);
            dropLoot(*world, actor, killer);
        }
    }
}
