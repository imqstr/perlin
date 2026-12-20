#ifdef NDEBUG
#undef NDEBUG
#endif
#include "world/level/Level.hpp"
#include "client/features/worldview/ParticleBlockCache.hpp"
#include "client/systems/renderer/DynamicLights.hpp"
#include "util/BoundedVectorPool.hpp"
#include <algorithm>
#include <array>
#include <bit>
#include <cassert>
#include <chrono>
#include <cmath>
#include <iostream>
#include <limits>
#include <random>

using namespace perlin;
int main() {
    std::mt19937 rng(845711);
    // Reference the original precipitation scan, including liquid-only sections.
    Chunk rain;
    rain.SetLiquid(0, 110, 0, 3);
    rain.Set(1, 150, 0, 5);
    rain.SetLiquid(1, 147, 0, 3);
    rain.Set(1, 130, 0, 2);
    rain.Set(2, 300, 0, 2);
    const auto blocksRain = [](uint16_t id) {
        return id == 2;
    };
    for (int x = 0; x < 4; ++x)
        for (int y = Chunk::MIN_Y; y < Chunk::MIN_Y + Chunk::HEIGHT; ++y) {
            int top = y;
            while (top >= Chunk::MIN_Y && !blocksRain(rain.Get(x, top, 0)) && !rain.GetLiquid(x, top, 0))
                --top;
            assert(rain.FindBlockBelowPure(x, 0, y, blocksRain, true) == top);
        }
    assert(rain.FindBlockBelowPure(1, 0, 319, blocksRain) == 130);
    {
        Level world;
        worldview::ParticleBlockCache probes(world);
        assert(probes.Get(-1, 70, -1) == 0);
        world.EnsureChunk(-1, -1);
        world.SetBlock(-1, 70, -1, 3);
        world.SetBlock(-1, 198, -1, 7);
        // Same cache slot, different height. A hit must compare the complete position.
        for (int i = 0; i < 4; ++i) {
            assert(probes.Get(-1, 70, -1) == 3);
            assert(probes.Get(-1, 70, -1) == 3);
            assert(probes.Get(-1, 198, -1) == 7);
        }
        world.SetBlock(-1, 198, -1, 0);
        assert(probes.Get(-1, 198, -1) == 0);
        assert(probes.Get(-1, 70, -1) == 3);
        world.RemoveChunk(-1, -1);
        assert(probes.Get(-1, 70, -1) == 0);
    }
    Level level;
    std::array<uint16_t, 4096> cells;
    for (int cx = -2; cx <= 2; ++cx)
        for (int cz = -2; cz <= 2; ++cz) {
            if (rng() % 4 == 0)
                continue;
            level.EnsureChunk(cx, cz);
            for (int s = -4; s < 20; ++s) {
                const auto mode = rng() % 4;
                if (!mode)
                    continue;
                if (mode == 1)
                    cells.fill(static_cast<uint16_t>(rng() % 20));
                else if (mode == 2)
                    for (auto& id : cells)
                        id = static_cast<uint16_t>(rng() % 20);
                else
                    for (auto& id : cells)
                        id = static_cast<uint16_t>(rng() % 1024);
                level.SetSubChunk(cx, cz, s, cells.data());
            }
        }
    for (int i = 0; i < 100000; ++i) {
        const int x = int(rng() % 120) - 60, z = int(rng() % 120) - 60;
        int y = int(rng() % 600) - 130;
        if (i % 113 == 0)
            y = std::numeric_limits<int>::max();
        if (i % 127 == 0)
            y = std::numeric_limits<int>::min();
        const unsigned mode = rng() % 5, chosen = rng() % 1024;
        auto accept = [=](uint16_t id) {
            switch (mode) {
            case 0:
                return id == 0;
            case 1:
                return id != 0;
            case 2:
                return id == chosen;
            case 3:
                return id % 11 == 0;
            default:
                return false;
            }
        };
        assert(level.FindBlockBelow(x, z, y, accept) == level.FindBlockBelowPure(x, z, y, accept));
        if (i % 32 == 0)
            level.SetBlock(x, y, z, uint16_t(rng() % 1024));
    }
    std::cout << "100000 section/column search equivalence comparisons passed\n";
    Level air;
    air.EnsureChunk(0, 0);
    air.SetBlock(3, -64, 4, 7);
    auto scan = [&](bool fast) {
        size_t calls = 0;
        int sum = 0;
        const auto start = std::chrono::steady_clock::now();
        for (int i = 0; i < 100000; ++i) {
            auto accept = [&](uint16_t id) {
                ++calls;
                return id != 0;
            };
            sum += fast ? air.FindBlockBelowPure(3, 4, 319, accept) : air.FindBlockBelow(3, 4, 319, accept);
        }
        assert(sum == -6400000);
        std::cout
            << (fast ? "Section-aware" : "Original") << ": " << calls << " predicate calls; "
            << std::chrono::duration<double, std::milli>(std::chrono::steady_clock::now() - start).count()
            << " ms\n";
    };
    scan(false);
    scan(true);
    auto old = [](const std::vector<dynlight::Light>& lights, glm::dvec3 p) {
        float best = 0.0f;
        for (const auto& l : lights)
            best = std::max(best, l.level - static_cast<float>(glm::distance(l.pos, p)));
        return std::clamp(best, 0.0f, 15.0f);
    };
    for (int t = 0; t < 100000; ++t) {
        std::vector<dynlight::Light> lights;
        for (int j = 0; j < 16; ++j) {
            auto x = double(int(rng() % 100000) - 50000) / 1000.;
            auto y = double(int(rng() % 100000) - 50000) / 1000.;
            auto z = double(int(rng() % 100000) - 50000) / 1000.;
            if (t % 5 == 0) {
                x = 16.0 + double(int(rng() % 7) - 3) * 1e-7;
                y = z = 0;
            }
            if (t % 23 == 0)
                x = std::numeric_limits<double>::quiet_NaN();
            if (t % 29 == 0)
                x = std::numeric_limits<double>::infinity();
            lights.push_back({glm::dvec3(x, y, z), float(rng() % 20)});
        }
        const glm::dvec3 p(0, 0, 0);
        assert(std::bit_cast<uint32_t>(old(lights, p)) ==
               std::bit_cast<uint32_t>(dynlight::LevelAt(lights, p)));
    }
    std::cout << "100000 dynamic light bit-exact comparisons passed\n";
    BoundedVectorPool<uint32_t, 4096, 8> pool;
    for (int t = 0; t < 10000; ++t) {
        std::vector<std::vector<uint32_t>> active;
        for (unsigned j = 0; j < rng() % 20 + 1; ++j) {
            auto v = pool.Acquire();
            assert(v.empty());
            v.resize(rng() % 2048, 7);
            active.push_back(std::move(v));
        }
        for (auto& v : active)
            pool.Release(std::move(v));
        assert(pool.RetainedBytes() <= 4096);
        if (t % 13 == 0) {
            pool.Clear();
            assert(pool.RetainedBytes() == 0);
        }
    }
    pool.Clear();
    assert(pool.RetainedBytes() == 0);
    std::cout << "10000 scratch pool budget/reuse tests passed\n";
}
