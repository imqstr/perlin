// Systems on their own: a registry, a few components and one turn, without a server.
#include "test_util.hpp"

#include "world/actor/Turn.hpp"
#include "world/actor/component/Components.hpp"
#include "world/actor/mob/MobComponents.hpp"
#include "world/actor/mob/MobRegistry.hpp"
#include "world/actor/system/GrowthSystem.hpp"
#include "world/actor/system/HurtRecoverySystem.hpp"
#include "world/actor/system/LoveSystem.hpp"
#include "world/actor/system/MobMotionSystem.hpp"

#include <cstdio>

using namespace perlin::server;
using namespace perlin::server::actor;

namespace {
    entt::handle make(entt::registry& world, const char* type) {
        const entt::handle mob(world, world.create());
        const auto* known = MobRegistry::Instance().Find(type);
        CHECK(known);
        mob.emplace<ActorId>(kFirstActorId);
        mob.emplace<Definition>(&known->def);
        mob.emplace<Position>();
        mob.emplace<Velocity>();
        describeMob(mob, *known);
        return mob;
    }

    void definitions() {
        entt::registry world;
        const auto creeper = make(world, "minecraft:creeper"), sheep = make(world, "minecraft:sheep"),
                   enderman = make(world, "minecraft:enderman"),
                   dragon = make(world, "minecraft:ender_dragon");
        CHECK((creeper.all_of<Explodes, Hunts, Hostile>()));
        CHECK(!creeper.all_of<Fuse>()); // only while it swells
        CHECK((sheep.all_of<Woolly, Breeds, Grows, Timid>()) && !(sheep.any_of<Hunts, Explodes>()));
        CHECK(enderman.all_of<Hostile>() && !enderman.all_of<Hunts>());
        CHECK((dragon.all_of<Dragon, Orbit>()) && !(dragon.any_of<Pace, Bow>()));
        CHECK((make(world, "minecraft:parched").all_of<Undead, ResistsPoison>()));
        CHECK(!make(world, "minecraft:spider").all_of<Undead>());
    }

    void turnsOnlyReachMatchingActors() {
        entt::registry world;
        const auto cow = make(world, "minecraft:cow"), bat = make(world, "minecraft:bat");
        const auto falls = turn<fall>(world);
        falls(cow);
        falls(bat);
        CHECK(cow.get<Velocity>().y < 0 && bat.get<Velocity>().y == 0);
        cow.emplace<InWater>();
        const double before = cow.get<Velocity>().y;
        falls(cow);
        CHECK(cow.get<Velocity>().y == before);
    }

    void statesEndWithTheirTime() {
        entt::registry world;
        world.ctx().emplace<Outbox>();
        const auto calf = make(world, "minecraft:cow");
        calf.emplace<Baby>(2);
        const auto grows = turn<growUp>(world);
        grows(calf);
        CHECK(calf.all_of<Baby>());
        calf.emplace<GrowthPaused>();
        grows(calf);
        CHECK(calf.all_of<Baby>());
        calf.remove<GrowthPaused>();
        grows(calf);
        CHECK(!calf.all_of<Baby>() && world.ctx().get<Outbox>().events.size() == 1);

        calf.emplace<InLove>(1);
        calf.emplace<Courting>(kFirstActorId + 1);
        turn<fallOutOfLove>(world)(calf);
        CHECK(!(calf.any_of<InLove, Courting>()));

        const auto dragon = make(world, "minecraft:ender_dragon");
        calf.emplace<Invulnerable>(4);
        dragon.emplace<Invulnerable>(4);
        const auto recovers = turn<recoverFromHurt>(world);
        for (int i = 0; i < 2; ++i) {
            recovers(calf);
            recovers(dragon);
        }
        CHECK(calf.all_of<Invulnerable>() && !dragon.all_of<Invulnerable>());
    }
}

int main() {
    definitions();
    turnsOnlyReachMatchingActors();
    statesEndWithTheirTime();
    std::printf("actor_systems_test: %d failures\n", g_failed);
    return g_failed ? 1 : 0;
}
