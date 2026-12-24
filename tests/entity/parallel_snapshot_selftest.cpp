#include "client/systems/actor/EntityTracker.hpp"
#include "util/ThreadPool.hpp"

#include <gtest/gtest.h>

using namespace perlin;

class ParallelSnapshotTest : public testing::Test {
protected:
    ParallelSnapshotTest() {
        for (int i = 1; i <= 2048; ++i)
            add(i);
    }
    entity::EntityTracker tracker;
    ThreadPool pool{3};
    std::vector<entity::Entity> serial, parallel;
    void add(int i) {
        tracker.AddPlayer(i, i, "id" + std::to_string(i), "Player " + std::to_string(i), {i, 64, 0}, 0, 0, 0,
                          0, "minecraft:diamond_sword");
        tracker.SetPropertyText(i, "test:name", std::to_string(i));
    }
    void compare() {
        tracker.Snapshot(serial);
        tracker.Snapshot(parallel, &pool);
        ASSERT_EQ(serial.size(), parallel.size());
        for (size_t i = 0; i < serial.size(); ++i) {
            const auto& a = serial[i];
            const auto& b = parallel[i];
            EXPECT_EQ(a.runtimeId, b.runtimeId);
            EXPECT_EQ(a.uuid, b.uuid);
            EXPECT_EQ(a.name, b.name);
            EXPECT_EQ(a.pos, b.pos);
            EXPECT_EQ(a.mainHand, b.mainHand);
            EXPECT_EQ(a.propText.at("test:name"), b.propText.at("test:name"));
        }
    }
    std::vector<entity::CollisionActor> collision;
    void checkCollision() {
        for (bool mobs : {false, true}) {
            tracker.SnapshotCollision(collision, mobs);
            auto actors = tracker.Snapshot();
            size_t n = 0;
            for (const auto& e : actors) {
                entity::CollisionActor current;
                if (!entity::CopyCollisionActor(e, current, mobs))
                    continue;
                ASSERT_LT(n, collision.size());
                EXPECT_EQ(collision[n].runtimeId, current.runtimeId);
                EXPECT_EQ(collision[n].pos, current.pos);
                EXPECT_EQ(collision[n].boxHeight, current.boxHeight);
                ++n;
            }
            EXPECT_EQ(n, collision.size());
        }
    }
};

TEST_F(ParallelSnapshotTest, MatchesTheSerialSnapshot) {
    compare();
    checkCollision();
    tracker.SetFlags(5, entity::flag::Stackable);
    tracker.SetFlags(11, entity::flag::Stackable);
    checkCollision();
    tracker.SetFlags(5, 0);
    tracker.SetBoundingBox(11, .5f, 2);
    checkCollision();
    for (int i = 1; i <= 2048; i += 5) {
        tracker.Move(i, {double(i) + 0.125, 64.0, 4.0}, 0, 0, 0, true);
        tracker.SetPropertyText(i, "test:name", "changed");
    }
    compare();
    for (int i = 1; i <= 1024; ++i) {
        if (i % 2)
            tracker.RemoveRuntime(i);
        else
            tracker.Remove(i);
        add(i + 2048);
    }
    checkCollision();
    // Same size, different keys and potentially reused allocator addresses.
    compare();
    for (int i = 3073; i <= 8192; ++i)
        add(i);
    compare();
    tracker.Clear();
    compare();
    checkCollision();
    for (int i = 1; i <= 511; ++i)
        add(i);
    compare();
    add(512);
    compare();
    pool.Stop();
    compare();
}
