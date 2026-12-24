#include "client/systems/actor/EntityTracker.hpp"
#include "util/SimClock.hpp"

#include <gtest/gtest.h>

using perlin::SimClock;

class ActorLifecycleTest : public testing::Test {
protected:
    ActorLifecycleTest() {
        SimClock::EnterVirtual();
    }
    ~ActorLifecycleTest() override {
        SimClock::ExitVirtual();
    }

    perlin::entity::EntityTracker actors;
    void spawn(int runtime, int unique) {
        actors.AddPlayer(runtime, unique, "uuid", "name", {1, 2, 3}, 0, 0, 0, 0, "");
    }
};

TEST_F(ActorLifecycleTest, SpectatorFollowsTheUniqueId) {
    spawn(1, 42);
    actors.SetSpectator(1, true);
    EXPECT_FALSE(actors.Snapshot().front().spectator);
    actors.SetSpectator(42, true);
    EXPECT_TRUE(actors.Snapshot().front().spectator);
    actors.SetSpectator(42, false);
    EXPECT_FALSE(actors.Snapshot().front().spectator);
}

TEST_F(ActorLifecycleTest, ANewActorReplacesTheDyingOne) {
    spawn(1, 42);
    actors.SetSpectator(42, true);
    actors.SetHealth(1, 0);
    actors.Remove(42);
    ASSERT_EQ(actors.Snapshot().size(), 1);
    spawn(2, 42);
    EXPECT_FALSE(actors.Snapshot().front().spectator);
    EXPECT_EQ(actors.Count(), 1);
    EXPECT_EQ(actors.Snapshot().front().runtimeId, 2);
    actors.SetHealth(2, 0);
    actors.SetHealth(2, 10);
    actors.Remove(42);
    EXPECT_EQ(actors.Count(), 0);
}

TEST_F(ActorLifecycleTest, CorpsesStayForTheirDeathAnimation) {
    SimClock::EnterVirtual();

    for (int id = 1; id <= 128; ++id) {
        spawn(id, id);
        actors.SetHealth(id, 0);
        actors.Remove(id);
    }
    SimClock::Advance(1099);
    ASSERT_EQ(actors.Snapshot().size(), 128);
    SimClock::Advance(2);
    EXPECT_TRUE(actors.Snapshot().empty());
}

TEST_F(ActorLifecycleTest, MovingAwayMeansRespawned) {
    SimClock::EnterVirtual();

    // A player that moves away has respawned, unless the server already removed it.
    spawn(1, 42);
    actors.SetHealth(1, 0);
    EXPECT_TRUE(actors.Snapshot().front().dying);
    actors.Move(1, {9, 3, 3}, 0, 0, 0, true);
    EXPECT_FALSE(actors.Snapshot().front().dying);
    actors.SetHealth(1, 0);
    actors.Remove(42);
    actors.Move(1, {1, 3, 3}, 0, 0, 0, true);
    ASSERT_EQ(actors.Snapshot().size(), 1);
    EXPECT_TRUE(actors.Snapshot().front().dying);
    SimClock::Advance(1101);
    EXPECT_TRUE(actors.Snapshot().empty());
}

TEST_F(ActorLifecycleTest, CollectedItemsFlyToTheViewer) {
    SimClock::EnterVirtual();

    actors.SetViewer(999, {4, 0, 0});
    for (int id = 1; id <= 128; ++id) {
        actors.AddItem(id, id, {0, 0, 0}, "stone", 1, 0, 0, false);
        actors.Pickup(id, 999);
        actors.Remove(id);
    }
    SimClock::Advance(80);
    const auto items = actors.Snapshot();
    EXPECT_EQ(items.size(), 128);
    for (const auto& item : items) {
        EXPECT_EQ(item.scale, 0.5f);
        EXPECT_EQ(item.pos.x, 1.0);
    }
    actors.RemoveRuntime(1);
    spawn(1, 1000);
    SimClock::Advance(81);
    ASSERT_EQ(actors.Snapshot().size(), 1);
    EXPECT_EQ(actors.Snapshot().front().uniqueId, 1000);
    actors.Clear();
    EXPECT_TRUE(actors.Snapshot().empty());
}

TEST_F(ActorLifecycleTest, FindsTheNearestBoss) {
    const auto checkBosses = [&] {
        std::vector<uint64_t> expected;
        actors.Visit([&](const auto& actor) {
            if (actor.type == "minecraft:wither" || actor.type == "minecraft:ender_dragon") {
                expected.push_back(actor.runtimeId);
            }
        });
        const auto boss = actors.nearestBoss({}, 256);
        EXPECT_EQ(boss.has_value(), !expected.empty());
        if (boss) {
            EXPECT_EQ(boss->runtimeId, expected.back());
        }
    };
    const auto add = [&](int id, const char* type) {
        actors.AddEntity(id, id, type, {}, 0, 0, 0, 0, 1, 0, 0, 0, true);
    };
    checkBosses();
    add(1, "minecraft:wither");
    checkBosses();
    actors.SetHealth(1, 150);
    EXPECT_EQ(actors.nearestBoss({256, 0, 0}, 256)->progress, 0.5f);
    EXPECT_FALSE(actors.nearestBoss({257, 0, 0}, 256));
    add(2, "minecraft:ender_dragon");
    checkBosses();
    for (int i = 3; i < 512; ++i) {
        add(i, "minecraft:cow");
        if (i % 16 == 0) {
            checkBosses();
        }
    }
    add(2, "minecraft:cow");
    checkBosses();
    perlin::entity::LocalActor local;
    local.type = "minecraft:wither";
    const auto localId = perlin::entity::kLocalActorIdBase;
    EXPECT_TRUE(actors.UpsertLocalActor(localId, local));
    checkBosses();
    local.type = "minecraft:cow";
    EXPECT_TRUE(actors.UpsertLocalActor(localId, local));
    actors.RemoveRuntime(1);
    checkBosses();
    actors.Clear();
    checkBosses();
}

TEST_F(ActorLifecycleTest, ReusedSnapshotSlotsAreClean) {
    const auto add = [&](int id, const char* type) {
        actors.AddEntity(id, id, type, {}, 0, 0, 0, 0, 1, 0, 0, 0, true);
    };

    // A reused snapshot slot keeps nothing of the actor that was in it.
    std::vector<perlin::entity::Entity> slots;
    for (const char* type : {"minecraft:tnt", "minecraft:arrow", "minecraft:slime", "minecraft:boat"}) {
        add(1, type);
        actors.ArrowShake(1);
        actors.SetBoundingBox(1, 1, 1);
        actors.SetProperty(1, "test:key", 1);
        actors.Snapshot(slots);
        ASSERT_EQ(slots.size(), 1);
        EXPECT_TRUE(slots[0].boxSent);
        EXPECT_TRUE(slots[0].javaEdition);
        EXPECT_EQ(slots[0].props.size(), 1);
        EXPECT_EQ((slots[0].fuseTicks == 80), (slots[0].type == "minecraft:tnt"));
        EXPECT_EQ(slots[0].arrowStopped, (slots[0].type == "minecraft:arrow"));
        actors.Clear();
        actors.AddEntity(2, 2, "minecraft:cow", {}, 0, 0, 0, 0, 1, 0, 0, 0);
        actors.Snapshot(slots);
        const auto& cow = slots[0];
        EXPECT_EQ(slots.size(), 1);
        EXPECT_EQ(cow.runtimeId, 2);
        EXPECT_EQ(cow.fuseTicks, -1);
        EXPECT_FALSE(cow.arrowStopped);
        EXPECT_EQ(cow.arrowShakeTicks, 0);
        EXPECT_FALSE(cow.boxSent);
        EXPECT_EQ(cow.boxWidth, -1);
        EXPECT_FALSE(cow.javaEdition);
        EXPECT_TRUE(cow.props.empty());
        EXPECT_TRUE(cow.onGround);
        EXPECT_FALSE(cow.ticked);
        actors.Clear();
    }
}

TEST_F(ActorLifecycleTest, ReusedLocalActorsAreClean) {
    SimClock::EnterVirtual();
    perlin::entity::LocalActor local;
    const auto localId = perlin::entity::kLocalActorIdBase;

    // A reused snapshot slot keeps nothing of the actor that was in it.
    std::vector<perlin::entity::Entity> slots;
    local.type = "minecraft:tnt";
    local.variables = {{"test", 1.f}};
    EXPECT_TRUE(actors.UpsertLocalActor(localId, local));
    actors.SetFlags(localId, 1);
    local.type = "minecraft:cow";
    local.variables.clear();
    EXPECT_TRUE(actors.UpsertLocalActor(localId, local));
    actors.Snapshot(slots);
    ASSERT_EQ(slots.size(), 1);
    EXPECT_TRUE(slots[0].localOnly);
    EXPECT_EQ(slots[0].flags, 0);
    EXPECT_TRUE(slots[0].molangVariables.empty());
}
