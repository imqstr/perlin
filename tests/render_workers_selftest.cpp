#ifdef NDEBUG
#undef NDEBUG
#endif
#include "util/ThreadPool.hpp"
#include "util/FairSharedMutex.hpp"
#include <cassert>
#include <atomic>
#include <chrono>
#include <future>
#include <numeric>
#include <random>
#include <iostream>
#include <vector>

int main() {
    using namespace perlin;
    for (int cam = -80; cam <= 80; ++cam)
        for (int pos = -10; pos <= 10; ++pos) {
            const int chunk = (cam - (cam < 0 ? 15 : 0)) / 16;
            if (std::abs(pos * 16 + 8 - cam) <= 40)
                assert(HasUrgentMesh(chunk, -3, [&](int x, int z) {
                    return x == pos && z == -3;
                }));
        }
    int probes = 0;
    assert(!HasUrgentMesh(0, 0, [&](int, int) {
        ++probes;
        return false;
    }));
    assert(probes == 49);
    for (unsigned c = 1; c <= 256; ++c)
        for (bool mobile : {false, true}) {
            const auto p = ChooseRenderWorkers(c, mobile);
            assert(p.mesh >= 1 && p.mesh <= (mobile ? 4u : 16u));
            assert(p.decode <= 4 && p.generation >= 1 && p.uploadBytes >= (4ull << 20));
            if (c >= 4)
                assert(p.mesh + p.decode + p.generation <= c - 2);
        }
    assert(TerrainPageBytes(1ull << 30, 4, false) == (16ull << 20));
    assert(TerrainPageBytes(4ull << 30, 4, false) == (32ull << 20));
    assert(TerrainPageBytes(16ull << 30, 16, false) == (256ull << 20));
    assert(ChooseRenderWorkers(2, false, true).mesh == 1);
    assert(ChooseRenderWorkers(6, false, true).mesh == 2);
    assert(ChooseRenderWorkers(12, false, true).mesh == 3);
    assert(ChooseRenderWorkers(12, false, true).generation == 2);
    assert(ChooseRenderWorkers(12, false, true).uploadBytes == (8ull << 20));
    if (sizeof(void*) >= 8) {
        assert(ChooseRenderWorkers(12, false).general == 8);
        assert(ChooseRenderWorkers(6, false).general == 4);
    }
    assert(ChooseRenderWorkers(12, false, false, true).general <= 2);
    assert(ChooseRenderWorkers(4, false).decode == 0);
    assert(ChooseRenderWorkers(4, false).mesh == 1);
    assert(WorkerOverride("0", 4, 0, 32) == 0);
    assert(WorkerOverride("3bad", 4, 0, 32) == 4);
    assert(WorkerOverride("-1", 4, 0, 32) == 4);
    assert(MeshMaintenanceMs(80, 120) < MeshMaintenanceMs(16, 60));
    assert(CanUploadMesh(0, 100, 10, 0));
    assert(!CanUploadMesh(100, 1, 10, 1));
    assert(CanUploadMesh(4, 6, 10, 1));
    for (size_t threads : {0u, 1u, 2u, 4u, 8u}) {
        ThreadPool pool(threads);
        std::vector<std::atomic<unsigned>> counts(10000);
        for (int repeat = 0; repeat < 10; ++repeat)
            pool.ParallelFor(counts.size(), [&](size_t i) {
                ++counts[i];
            });
        for (auto& c : counts)
            assert(c == 10);
        const auto caller = std::this_thread::get_id();
        pool.ParallelFor(
            1000,
            [&](size_t) {
                assert(std::this_thread::get_id() == caller);
            },
            0);
        if (threads) {
            std::promise<void> done;
            auto ready = done.get_future();
            pool.Submit([&] {
                pool.ParallelFor(100, [&](size_t i) {
                    ++counts[i];
                });
                done.set_value();
            });
            assert(ready.wait_for(std::chrono::seconds(3)) == std::future_status::ready);
        }
    }
    {
        FairSharedMutex level;
        int data = 0;
        std::vector<std::thread> group;
        for (int i = 0; i < 6; ++i)
            group.emplace_back([&, i] {
                for (int j = 0; j < 10000; ++j) {
                    if (i < 2) {
                        std::unique_lock lock(level);
                        ++data;
                    } else {
                        std::shared_lock lock(level);
                        assert(data >= 0 && data <= 20000);
                    }
                }
            });
        for (auto& thread : group)
            thread.join();
        assert(data == 20000);
        assert(level.try_lock_shared());
        level.unlock_shared();
    }
    // Count real comparison calls in the production prefix selector vs full sorting.
    std::vector<unsigned> pending(65536);
    std::iota(pending.begin(), pending.end(), 0);
    std::mt19937 rng(8675309);
    std::shuffle(pending.begin(), pending.end(), rng);
    auto baseline = pending;
    uint64_t fullComparisons = 0, prefixComparisons = 0;
    std::sort(baseline.begin(), baseline.end(), [&](unsigned a, unsigned b) {
        ++fullComparisons;
        return a < b;
    });
    baseline.resize(128);
    SelectMeshQueue(pending, 128, [&](unsigned a, unsigned b) {
        ++prefixComparisons;
        return a < b;
    });
    assert(pending == baseline && prefixComparisons < fullComparisons);
    std::cout << "65536 jobs, best 128: " << fullComparisons << " full-sort comparisons, "
              << prefixComparisons << " prefix comparisons; identical selected jobs\n";
    // Controlled queue order and starvation prevention.
    ThreadPool pool(1);
    std::promise<void> release, started, finished;
    auto gate = release.get_future();
    auto began = started.get_future();
    auto end = finished.get_future();
    std::vector<int> order;
    pool.Submit([&] {
        started.set_value();
        gate.wait();
    });
    began.wait();
    int callerWork = 0;
    for (int i = 0; i < 64; ++i)
        pool.ParallelFor(512, [&](size_t) {
            ++callerWork;
        });
    assert(callerWork == 64 * 512 && pool.Pending() == 0);
    pool.Submit([&] {
        order.push_back(0);
    });
    for (int i = 1; i <= 8; i++)
        pool.Submit(
            [&, i] {
                order.push_back(i);
            },
            true);
    pool.Submit([&] {
        order.push_back(9);
        finished.set_value();
    });
    release.set_value();
    end.wait();
    pool.Stop();
    assert(order.size() == 10 && order[0] == 1 && order[4] == 0);
    std::cout << "worker policy, nested parallel loops, priorities, upload bounds passed\n";
    for (auto c : {2u, 4u, 8u, 16u, 32u}) {
        auto p = ChooseRenderWorkers(c, false);
        std::cout << c << " cores: " << p.mesh << " mesh, " << p.decode << " decode helpers, " << p.generation
                  << " generation, " << (p.uploadBytes >> 20) << " MiB\n";
    }
}
