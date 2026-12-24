#include "client/ui/draw/MeshLifetime.hpp"
#include <gtest/gtest.h>
#include <functional>
#include <unordered_set>
#include <cstdlib>
using namespace perlin;
using namespace perlin::ui::draw;
class UiMeshLifetimeTest : public testing::Test {
protected:
    std::unordered_set<uint32_t> alive;
    uint32_t id = 0;
    size_t created = 0;
    std::function<void(uint32_t)> release = [this](uint32_t h) {
        EXPECT_EQ(alive.erase(h), 1);
    };
    void upload(std::vector<Batch>& b) {
        for (auto& x : b)
            if (!x.mesh) {
                x.mesh = ++id;
                alive.insert(id);
                ++created;
            }
    }
};

TEST_F(UiMeshLifetimeTest, BatchesKeepTheirMesh) {
    std::vector<Batch> current;
    for (int tick = 0; tick < 10000; ++tick) {
        std::vector<Batch> next(31);
        for (size_t i = 0; i < next.size(); ++i) {
            next[i].vertices.push_back({float(i), 0, 0, 0xffffffff, 0, 0});
            next[i].indices = {0};
        }
        next[0].vertices[0].x = float(tick); // only one mesh actually changes
        ReconcileMeshes(current, next, release);
        upload(next);
        current = std::move(next);
        ASSERT_EQ(alive.size(), 31);
    }
    EXPECT_EQ(created, 10030);
    ReleaseMeshes(current, release);
    EXPECT_TRUE(alive.empty());
}

TEST_F(UiMeshLifetimeTest, MovedBatchesKeepTheirMesh) {
    std::vector<Batch> current;
    // Adding/removing a first batch used to reupload every shifted mesh.
    size_t shiftedStart = created;
    current.resize(100);
    for (size_t i = 0; i < current.size(); ++i) {
        current[i].vertices.push_back({float(i), 0, 0, 0xffffffff, 0, 0});
        current[i].indices = {0};
    }
    upload(current);
    std::vector<Batch> moved(101);
    moved[0].vertices.push_back({-1, 0, 0, 0xffffffff, 0, 0});
    moved[0].indices = {0};
    for (size_t i = 0; i < current.size(); ++i) {
        moved[i + 1].vertices = current[i].vertices;
        moved[i + 1].indices = current[i].indices;
    }
    ReconcileMeshes(current, moved, release);
    upload(moved);
    EXPECT_EQ(created - shiftedStart, 101);
    EXPECT_EQ(alive.size(), 101);
    std::vector<Batch> removed(100);
    for (size_t i = 0; i < removed.size(); ++i) {
        removed[i].vertices = moved[i + 1].vertices;
        removed[i].indices = moved[i + 1].indices;
    }
    ReconcileMeshes(moved, removed, release);
    upload(removed);
    EXPECT_EQ(created - shiftedStart, 101);
    EXPECT_EQ(alive.size(), 100);
    ReleaseMeshes(removed, release);
    EXPECT_TRUE(alive.empty());
}

TEST_F(UiMeshLifetimeTest, ChangedVerticesUpdateInPlace) {
    // Geometry changes in stable batches must update rather than churn GPU handles.
    std::vector<Batch> animated(31);
    for (size_t i = 0; i < animated.size(); ++i) {
        animated[i].vertices.push_back({float(i), 0, 0, 0xffffffff, 0, 0});
        animated[i].indices = {0};
    }
    const size_t start = created;
    upload(animated);
    size_t updates = 0;
    const auto update = [&](uint32_t h, const Batch&) {
        EXPECT_TRUE(alive.contains(h));
        ++updates;
        return true;
    };
    for (int tick = 1; tick <= 10000; ++tick) {
        auto next = animated;
        for (auto& b : next)
            b.mesh = 0;
        next[0].vertices[0].abgr = uint32_t(tick);
        ReconcileMeshes(animated, next, release, update);
        upload(next);
        animated = std::move(next);
        ASSERT_EQ(alive.size(), 31);
    }
    EXPECT_EQ(created - start, 31);
    EXPECT_EQ(updates, 10000);
    // Changing the size or a backend rejecting update still creates a fresh mesh.
    auto resized = animated;
    for (auto& b : resized)
        b.mesh = 0;
    resized[0].vertices.push_back(resized[0].vertices.front());
    ReconcileMeshes(animated, resized, release, update);
    upload(resized);
    EXPECT_EQ(created - start, 32);
    EXPECT_EQ(updates, 10000);
    ReleaseMeshes(resized, release);
    EXPECT_TRUE(alive.empty());
}

TEST_F(UiMeshLifetimeTest, SwappedLabelsKeepTheirMesh) {
    // Adding/removing a first batch used to reupload every shifted mesh.
    size_t shiftedStart = created;

    // Two batches can share all sampled ranges but differ inside a text run.
    std::vector<Batch> labels(2);
    for (auto& label : labels) {
        label.vertices.resize(256);
        label.indices.resize(384);
    }
    labels[1].vertices[64].x = 1.f;
    upload(labels);
    const auto first = labels[0].mesh, second = labels[1].mesh;
    auto swapped = labels;
    std::swap(swapped[0], swapped[1]);
    swapped[0].mesh = swapped[1].mesh = 0;
    ReconcileMeshes(labels, swapped, release);
    EXPECT_EQ(swapped[0].mesh, second);
    EXPECT_EQ(swapped[1].mesh, first);
    auto changed = swapped;
    for (auto& label : changed) {
        label.mesh = 0;
        label.indices[80] = 3;
    }
    ReconcileMeshes(swapped, changed, release);
    EXPECT_FALSE(changed[0].mesh);
    EXPECT_FALSE(changed[1].mesh);
    EXPECT_TRUE(alive.empty());
    created = shiftedStart;
}
