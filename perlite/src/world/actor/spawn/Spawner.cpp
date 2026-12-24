#include "world/actor/spawn/Spawner.hpp"

#include "world/actor/Turn.hpp"
#include "world/actor/access/Budget.hpp"
#include "world/actor/access/Level.hpp"
#include "world/actor/access/Outbox.hpp"
#include "world/actor/access/Random.hpp"
#include "world/actor/access/Roster.hpp"
#include "world/actor/component/Components.hpp"
#include "world/actor/mob/MobComponents.hpp"
#include "world/actor/mob/MobDef.hpp"
#include "world/actor/mob/MobRegistry.hpp"
#include "world/actor/projectile/Facing.hpp"
#include "world/actor/projectile/FireworkRules.hpp"
#include "world/actor/projectile/Flight.hpp"
#include "world/actor/projectile/ProjectileKinds.hpp"
#include "world/inventory/Inventory.hpp"
#include "world/level/block/BlockCatalog.hpp"

#include <algorithm>
#include <cmath>
#include <numbers>
#include <string>

namespace perlin::server::actor {
    namespace {
        MobDef thing(const char* id, float size) {
            MobDef def;
            def.id = id;
            def.width = def.height = size;
            def.health = 1;
            def.speed = 0;
            return def;
        }

        struct HookGuard {
            bool& running;
            explicit HookGuard(bool& running) : running(running) {
                running = true;
            }
            ~HookGuard() {
                running = false;
            }
        };

        int sheepColor(Random& random) {
            // Approximate native temperate distribution; climate-specific palettes are not yet applied.
            const int n = random.below(100000);
            return n < 81836 ? 0 : n < 86836 ? 15 : n < 91836 ? 8 : n < 96836 ? 7 : n < 99836 ? 12 : 6;
        }

        int16_t itemInHand(const MobDef& def, Random& random) {
            const bool usual = def.heldOdds <= 1 || random.oneIn(def.heldOdds);
            const auto* item = BlockCatalog::Instance().ItemByName(usual ? def.held : def.heldElse);
            return item ? item->networkId : int16_t{0};
        }
    }

    uint64_t Spawner::newId() const {
        return world->ctx().get<Roster>().nextId++;
    }

    entt::handle Spawner::place(uint64_t id, const MobDef& def, const Position& position) const {
        const entt::handle actor(*world, world->create());
        actor.emplace<ActorId>(id);
        actor.emplace<Definition>(&def);
        actor.emplace<Position>(position);
        actor.emplace<Velocity>();
        actor.emplace<Rotation>();
        actor.emplace<Age>();
        actor.emplace<Health>(def.health, def.health);
        auto& roster = world->ctx().get<Roster>();
        roster.actors.push_back(actor);
        roster.byId[id] = actor;
        world->ctx().get<Outbox>().spawned.push_back(actor);
        return actor;
    }

    entt::handle Spawner::restore(uint64_t id, const MobDef& def, const Position& position) const {
        auto& roster = world->ctx().get<Roster>();
        roster.nextId = std::max(roster.nextId, id + 1);
        const auto actor = place(id, def, position);
        actor.emplace<Persistent>();
        return actor;
    }

    entt::handle Spawner::mob(const std::string& identifier, double x, double y, double z, bool persistent,
                              const SpawnLook* look) const {
        if (identifier == "minecraft:arrow" || identifier == "arrow") {
            return projectile(ProjectileType::Arrow, x, y, z, 0, 0, 0, 0, false);
        }
        // A spawn callback may change actors but may not spawn a mob that asks it again.
        static thread_local bool asking = false;
        const MobType* type = MobRegistry::Instance().Find(identifier);
        if (!type || asking) {
            return {};
        }
        const MobDef& def = type->def;
        const uint64_t id = newId();
        {
            const HookGuard guard(asking);
            if (world->ctx().get<Level>().server.events.EntitySpawn(def.id, id, x, y, z,
                                                                    !look && !persistent)) {
                return {};
            }
        }
        auto& random = world->ctx().get<Random>();
        const auto mob = place(id, def, {x, y, z});
        describeMob(mob, *type);
        if (!type->sizes.empty()) {
            resize(mob, random.below(static_cast<int>(type->sizes.size())));
        } else if (!type->variants.empty()) {
            mob.emplace<Variant>(
                type->variants[static_cast<size_t>(random.below(static_cast<int>(type->variants.size())))]);
        }
        if (persistent || mob.all_of<Dragon>()) {
            mob.emplace<Persistent>();
        }
        if (*def.held) {
            if (const int16_t held = itemInHand(def, random)) {
                mob.emplace<HeldItem>(held);
            }
        }
        if (mob.all_of<Woolly>()) {
            mob.emplace<Color>(sheepColor(random));
        }
        auto& rotation = mob.get<Rotation>();
        rotation.yaw = rotation.headYaw = static_cast<float>(random.below(360));
        if (look) {
            rotation = {look->yaw, look->yaw, look->pitch};
            if (look->baby) {
                mob.emplace<Baby>();
            }
            if (!look->name.empty()) {
                mob.emplace<CustomName>(look->name);
            }
        }
        return mob;
    }

    entt::handle Spawner::dragon(double x, double y, double z) const {
        const auto dragon = mob("minecraft:ender_dragon", x, y, z);
        if (dragon) {
            auto& rotation = dragon.get<Rotation>();
            rotation.yaw = rotation.headYaw = static_cast<float>(world->ctx().get<Random>().below(360));
        }
        return dragon;
    }

    entt::handle Spawner::crystal(double x, double y, double z, bool showBase) const {
        static const MobDef def = thing("minecraft:ender_crystal", 2.0f);
        const auto crystal = place(newId(), def, {x, y, z});
        crystal.emplace<EndCrystal>(showBase);
        crystal.emplace<Persistent>();
        return crystal;
    }

    entt::handle Spawner::fallingBlock(double x, double y, double z, uint16_t block) const {
        static const MobDef def = thing("minecraft:falling_block", 0.98f);
        const auto falling = place(newId(), def, {x, y, z});
        falling.emplace<FallingBlock>(block);
        falling.emplace<Ballistic>();
        falling.emplace<Persistent>();
        return falling;
    }

    entt::handle Spawner::tnt(double x, double y, double z, int fuse) const {
        static const MobDef def = thing("minecraft:tnt", 0.98f);
        const auto tnt = place(newId(), def, {x, y, z});
        const double angle = world->ctx().get<Random>().between(0.0, 1.0) * 2.0 * std::numbers::pi;
        tnt.get<Velocity>() = {-std::sin(angle) * 0.02, 0.2, -std::cos(angle) * 0.02};
        tnt.emplace<PrimedTnt>();
        tnt.emplace<Fuse>(fuse);
        tnt.emplace<Ballistic>();
        tnt.emplace<Persistent>();
        tnt.emplace<Pushed>();
        if (world->ctx().get<Budget>().fuseSounds-- > 0) {
            world->ctx().get<Level>().sound("Fuse", x, y, z);
        }
        return tnt;
    }

    entt::handle Spawner::projectile(ProjectileType type, double x, double y, double z, double vx, double vy,
                                     double vz, uint64_t shooter, bool recoverable,
                                     const ItemStack* ammunition) const {
        for (const double value : {x, y, z, vx, vy, vz}) {
            if (!std::isfinite(value)) {
                return {};
            }
        }
        const auto shot = place(newId(), projectileDef(type), {x, y, z});
        describeProjectile(shot, type);
        shot.emplace<Shooter>(shooter);
        shot.emplace<Persistent>();
        shot.emplace<Pushed>();
        shot.get<Velocity>() = {vx, vy, vz};
        face(shot.get<Rotation>(), {vx, vy, vz});
        if (auto* potion = shot.try_get<Potion>(); potion && ammunition) {
            potion->meta = ammunition->meta;
        }
        if (auto* firework = shot.try_get<Firework>(); firework && ammunition) {
            auto& random = world->ctx().get<Random>();
            const auto spec = fireworks::Read(*ammunition);
            const int first = random.below(6), second = random.below(7);
            *firework = {fireworks::Lifetime(spec, first, second), spec.stars};
        }
        if (recoverable && shot.all_of<ImpactDamage>()) {
            ItemStack stack;
            if (ammunition && type == ProjectileType::Trident) {
                stack = *ammunition;
                stack.stackId = 0;
            } else if (ammunition) {
                stack.networkId = ammunition->networkId;
                stack.meta = ammunition->meta;
            } else if (const auto* arrow = BlockCatalog::Instance().ItemByName("minecraft:arrow")) {
                stack.networkId = arrow->networkId;
            }
            stack.count = 1;
            shot.emplace<Recoverable>(std::move(stack));
        }
        return shot;
    }

    void Spawner::experience(double x, double y, double z, int amount) const {
        static const MobDef def = thing("minecraft:xp_orb", 0.25f);
        static constexpr int kSizes[] = {2477, 1237, 617, 307, 149, 73, 37, 17, 7, 3, 1};
        constexpr int kMostOrbs = 24;
        auto& random = world->ctx().get<Random>();
        for (int orbs = 1; amount > 0 && orbs <= kMostOrbs; ++orbs) {
            const int value = orbs == kMostOrbs ? amount : *std::ranges::find_if(kSizes, [&](int size) {
                return amount >= size;
            });
            amount -= value;
            const auto orb = place(newId(), def, {x, y, z});
            orb.emplace<ExperienceOrb>(std::min(value, 65535));
            const double vx = random.between(-0.1, 0.1) * 2.0;
            const double vy = 0.2 + std::abs(random.between(-0.1, 0.1));
            const double vz = random.between(-0.1, 0.1) * 2.0;
            orb.get<Velocity>() = {vx, vy, vz};
            orb.emplace<Persistent>();
            orb.emplace<Pushed>();
        }
    }

    entt::handle Spawner::item(uint64_t id, const ItemStack& stack, const Position& position,
                               const Velocity& velocity, int pickupDelay, bool fromFishing) const {
        const entt::handle item(*world, world->create());
        item.emplace<ActorId>(id);
        item.emplace<Position>(position);
        item.emplace<Velocity>(velocity);
        item.emplace<Age>();
        item.emplace<Ballistic>();
        item.emplace<DroppedItem>(stack, pickupDelay, fromFishing).stack.stackId = 0;
        world->ctx().get<Roster>().items.push_back(item);
        world->ctx().get<Outbox>().spawned.push_back(item);
        return item;
    }

    void Spawner::resize(entt::entity mob, int sizeClass) const {
        const auto& def = *world->get<Definition>(mob).def;
        const MobType* type = MobRegistry::Instance().TypeOf(&def);
        if (!type || sizeClass < 0 || sizeClass >= static_cast<int>(type->sizes.size())) {
            return;
        }
        const VanillaSize& size = type->sizes[static_cast<size_t>(sizeClass)];
        world->emplace_or_replace<SizeClass>(mob, sizeClass, size.width, size.height);
        world->emplace_or_replace<Variant>(mob, size.variant);
        const float health = size.health > 0 ? size.health : def.health;
        world->get<Health>(mob) = {health, health};
        if (size.damage >= 0) {
            world->emplace_or_replace<AttackDamage>(mob, size.damage);
        } else {
            world->remove<AttackDamage>(mob);
        }
    }

    void Spawner::remove(entt::entity actor) const {
        const uint64_t id = world->get<ActorId>(actor).value;
        if (world->all_of<Shown>(actor)) {
            world->ctx().get<Outbox>().gone.push_back(id);
        }
        if (!world->all_of<DroppedItem>(actor)) {
            world->ctx().get<Roster>().byId.erase(id);
        }
        world->destroy(actor);
    }
}
