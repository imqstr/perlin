// Measure the real tracker, including locking, property churn and snapshot
// copies. The client scenes separately measure animation, submission and FPS.
#include "Samples.hpp"
#include "util/ThreadPool.hpp"
#include "client/systems/actor/EntityTracker.hpp"

int main() {
    using namespace scene_test;
    using namespace perlin::entity;
    const int count = Setting("PERLIN_SCENE_TEST_ENTITIES", 20000, 1, 100000);
    const int steps = Setting("PERLIN_SCENE_TEST_STEPS", 120, 1, 10000);
    const int fields = Setting("PERLIN_SCENE_TEST_FIELDS", 4, 0, 16);
    const int churn = Setting("PERLIN_SCENE_TEST_CHURN", 5, 0, 100);
    const int helpers =
        Setting("PERLIN_SCENE_TEST_WORKERS", int(perlin::DefaultRenderWorkers().general), 0, 16);
    std::unique_ptr<perlin::ThreadPool> pool;
    if (helpers)
        pool = std::make_unique<perlin::ThreadPool>(helpers, false, "scene-copy");
    std::printf("workers=%d\n", helpers);
    EntityTracker tracker;
    for (int i = 1; i <= count; ++i) {
        const glm::dvec3 pos(i % 128, 64, i / 128);
        if (i % 8 == 0)
            tracker.AddPlayer(i, i, "uuid" + std::to_string(i), "Player " + std::to_string(i), pos, 0, 0, 0,
                              0, "minecraft:diamond_sword");
        else if (i % 8 == 1)
            tracker.AddItem(i, i, pos, "minecraft:diamond", 32, 0, 0, false);
        else {
            tracker.AddEntity(i, i, i % 8 == 2 ? "minecraft:falling_block" : "minecraft:zombie", pos, 0, 0, 0,
                              i % 32 == 3 ? flag::Stackable : 0, 1, 0, 0, 0);
            if (i % 8 != 2)
                tracker.SetAttribute(i, "minecraft:health", 0, 20, 20);
        }
        tracker.SetBoundingBox(i, 0.6f, 1.8f);
        for (int j = 0; j < fields; ++j)
            tracker.SetPropertyText(i, "scene:field" + std::to_string(j),
                                    "Property of actor " + std::to_string(i));
    }
    std::printf("actors=%d fields=%d churn_percent=%d steps=%d\n", count, fields, churn, steps);
    std::vector<Entity> entities;
    std::vector<CollisionActor> actors;
    std::vector<double> full, collision, spin, update;
    uint64_t digest = 0, solidHash = 0, spinHash = 0;
    for (int frame = -5; frame < steps; ++frame) {
        auto start = Clock::now();
        for (int k = 0; k < count * churn / 100; ++k) {
            const int i = 1 + ((frame + 5) * int64_t(count * churn / 100) + k) % count;
            tracker.Move(i, {double(i % 128) + frame * .05, 64, double(i / 128)}, 0, 0, 0, true);
            if (fields)
                tracker.SetPropertyText(i, "scene:field0",
                                        "Property updated on frame " + std::to_string(frame));
        }
        if (frame >= 0)
            update.push_back(Ms(start));
        start = Clock::now();
        tracker.Snapshot(entities, pool.get());
        if (frame >= 0)
            full.push_back(Ms(start));
        if (entities.size() != size_t(count))
            return 3;
        for (const auto& e : entities) {
            digest = digest * 1099511628211ull + e.runtimeId + static_cast<uint64_t>((e.pos.x + 1) * 1000);
            if (fields)
                digest = digest * 1099511628211ull + e.propText.at("scene:field0").size();
        }
        for (bool includeMobs : {false, true}) {
            start = Clock::now();
            tracker.SnapshotCollision(actors, includeMobs);
            if (frame >= 0)
                (includeMobs ? spin : collision).push_back(Ms(start));
            auto& hash = includeMobs ? spinHash : solidHash;
            for (const auto& e : actors) {
                if (!includeMobs && !(e.stackable || e.cushion || e.fallingBlock))
                    continue;
                hash = hash * 1099511628211ull + e.runtimeId;
            }
        }
    }
    Report("update", update, digest);
    Report("snapshot", full, digest);
    Report("collision", collision, solidHash);
    Report("spin_collision", spin, spinHash);
}
