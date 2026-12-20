#include "client/ui/draw/MeshLifetime.hpp"
#include <iostream>
#include <unordered_set>
#include <cstdlib>
using namespace perlin;
using namespace perlin::ui::draw;
int main() {
    std::unordered_set<uint32_t> alive;
    uint32_t id = 0;
    size_t created = 0;
    auto release = [&](uint32_t h) {
        if (alive.erase(h) != 1)
            std::abort();
    };
    auto upload = [&](std::vector<Batch>& b) {
        for (auto& x : b)
            if (!x.mesh) {
                x.mesh = ++id;
                alive.insert(id);
                ++created;
            }
    };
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
        if (alive.size() != 31)
            return 1;
    }
    if (created != 10030)
        return 2;
    ReleaseMeshes(current, release);
    if (!alive.empty())
        return 3;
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
    if (created - shiftedStart != 101 || alive.size() != 101)
        return 4;
    std::vector<Batch> removed(100);
    for (size_t i = 0; i < removed.size(); ++i) {
        removed[i].vertices = moved[i + 1].vertices;
        removed[i].indices = moved[i + 1].indices;
    }
    ReconcileMeshes(moved, removed, release);
    upload(removed);
    if (created - shiftedStart != 101 || alive.size() != 100)
        return 5;
    ReleaseMeshes(removed, release);
    if (!alive.empty())
        return 6;
    std::cout << "100 shifted batches: only one new mesh uploaded; removal reused all 100 meshes\n";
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
        if (!alive.contains(h)) std::abort();
        ++updates;
        return true;
    };
    for (int tick = 1; tick <= 10000; ++tick) {
        auto next = animated;
        for (auto& b : next) b.mesh = 0;
        next[0].vertices[0].abgr = uint32_t(tick);
        ReconcileMeshes(animated, next, release, update);
        upload(next);
        animated = std::move(next);
        if (alive.size() != 31) return 7;
    }
    if (created - start != 31 || updates != 10000) return 8;
    // Changing the size or a backend rejecting update still creates a fresh mesh.
    auto resized = animated;
    for (auto& b : resized) b.mesh = 0;
    resized[0].vertices.push_back(resized[0].vertices.front());
    ReconcileMeshes(animated, resized, release, update);
    upload(resized);
    if (created - start != 32 || updates != 10000) return 9;
    ReleaseMeshes(resized, release);
    if (!alive.empty()) return 10;
    std::cout << "10,000 animated geometry changes: 31 initial allocations, 10,000 in-place updates\n";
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
    if (swapped[0].mesh != second || swapped[1].mesh != first)
        return 11;
    auto changed = swapped;
    for (auto& label : changed) {
        label.mesh = 0;
        label.indices[80] = 3;
    }
    ReconcileMeshes(swapped, changed, release);
    if (changed[0].mesh || changed[1].mesh || !alive.empty())
        return 12;
    created = shiftedStart;
    std::cout << "10,000 scene replacements: max 31 active meshes, 0 after close, " << created
              << " uploads (vs 310,000)\n";
}
