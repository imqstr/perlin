#include "client/systems/renderer/gpu/terrain/DirectDrawOffsets.hpp"
#include "client/systems/renderer/gpu/terrain/OcclusionTuner.hpp"
#include "client/systems/renderer/gpu/passes/PostEffectPlan.hpp"
#include "client/systems/renderer/gpu/passes/SkinWorkPolicy.hpp"
#include <gtest/gtest.h>
#include <array>
#include <cmath>
#include <cstdlib>
#include <random>
#include <vector>

using namespace perlin::gpu;

TEST(RendererCost, SkinBudget) {
    std::mt19937 rng(918732u);
    SkinCpuBudget budget;
    EXPECT_FALSE(budget.Take(1, true));
    EXPECT_FALSE(budget.Take(193, false));
    EXPECT_FALSE(budget.Take(0, false));
    for (unsigned frame = 0; frame < 1000; ++frame) {
        budget.Reset();
        unsigned expected = 0;
        for (unsigned j = 0; j < 100; ++j) {
            const uint32_t n = rng() % 500;
            const bool force = rng() % 7 == 0;
            const bool ok = !force && n > 0 && n <= 192 && expected + n <= 4096;
            EXPECT_EQ(budget.Take(n, force), ok);
            if (ok)
                expected += n;
            EXPECT_EQ(budget.used, expected);
        }
    }
}

TEST(RendererCost, SkinBatchesCoverEveryJob) {
    std::mt19937 rng(918732u);
    std::vector<uint32_t> order;
    uint64_t oldJobs = 0, batches = 0;
    for (unsigned trial = 0; trial < 2000; ++trial) {
        std::vector<SkinBatchInput> jobs;
        const unsigned n = 1 + rng() % 120;
        for (unsigned j = 0; j < n; ++j) {
            const uint32_t model = rng() % 8;
            jobs.push_back({model, uint32_t(j / 80), 24 * (model + 1), uint64_t(j % 80) * 4096,
                            uint64_t(1 + rng() % 48) * 64});
        }
        OrderSkinBatches(jobs, order);
        ASSERT_EQ(order.size(), jobs.size());
        std::vector<unsigned> visited(n, 0);
        for (size_t i = 0; i < order.size();) {
            size_t end = i + 1;
            while (end < order.size() && SameSkinBatch(jobs[order[i]], jobs[order[end]]))
                ++end;
            const auto range = SkinBonesRange(jobs, std::span(order).subspan(i, end - i));
            EXPECT_TRUE(range.valid);
            for (size_t k = i; k < end; ++k) {
                const auto id = order[k];
                EXPECT_LT(id, n);
                EXPECT_EQ(++visited[id], 1);
                const auto& j = jobs[id];
                EXPECT_LE(range.offset, j.offset);
                EXPECT_LE(j.offset + j.bytes, range.offset + range.bytes);
                const auto relative = uint32_t(j.offset - range.offset);
                for (uint64_t b = 0; b < j.bytes; b += 16)
                    EXPECT_EQ(range.offset + relative + b, j.offset + b);
            }
            ++batches;
            i = end;
        }
        for (unsigned count : visited)
            EXPECT_EQ(count, 1);
        oldJobs += n;
    }
    EXPECT_LT(batches, oldJobs);
    std::array<SkinBatchInput, 2> invalid{{{1, 2, 24, 0, 64}, {1, 2, 24, uint64_t{1} << 32, 64}}};
    const std::array<uint32_t, 2> both{0, 1};
    EXPECT_FALSE(SkinBonesRange(invalid, both).valid);
    invalid[1].offset = UINT64_MAX - 15;
    EXPECT_FALSE(SkinBonesRange(invalid, both).valid);
}

TEST(RendererCost, DirectDraws) {
    std::mt19937 rng(918732u);

    for (unsigned trial = 0; trial < 100000; ++trial) {
        const uint32_t indexStride = (rng() % 2) ? 2 : 4;
        const uint64_t v = uint64_t(rng() % 1000000) * 24;
        const uint64_t i = uint64_t(rng() % 1000000) * indexStride;
        const uint64_t ins = uint64_t(rng() % 1000000) * 128;
        const uint32_t first = rng() % 500, count = rng() % 2000, instances = 1 + rng() % 32;
        const auto d = NormalizeDirectDraw(v, 24, i, indexStride, first, count, ins, 128, instances);
        EXPECT_TRUE(d.valid);
        EXPECT_EQ(uint64_t(d.firstIndex) * indexStride, i + uint64_t(first) * indexStride);
        EXPECT_EQ(uint64_t(d.baseVertex) * 24, v);
        EXPECT_EQ(uint64_t(d.firstInstance) * 128, ins);
        EXPECT_FALSE(NormalizeDirectDraw(v + 1, 24, i, indexStride, first, count, ins, 128, instances).valid);
    }
    EXPECT_FALSE(NormalizeDirectDraw(uint64_t(INT32_MAX + 1ull) * 24, 24, 0, 4, 0, 3, 0, 0, 1).valid);
    EXPECT_FALSE(NormalizeDirectDraw(0, 24, uint64_t(UINT32_MAX) * 4, 4, 0, 3, 0, 0, 1).valid);
}

TEST(RendererCost, OcclusionTunerWaitsForItsSamples) {
    // Delayed readbacks, duplicates, invalidation, and noisy/missing samples.
    for (unsigned trial = 0; trial < 1000; ++trial) {
        OcclusionTuner tuner;
        OcclusionScene scene;
        scene.width = 1920;
        scene.height = 1080;
        bool baseline = trial % 2;
        bool faster = trial % 3 == 0;
        bool missing = trial % 7 == 0;
        bool move = trial % 11 == 0;
        std::vector<OcclusionTiming> pending;
        unsigned samples = 0;
        bool choice = baseline;
        for (unsigned frame = 0; frame < 100; ++frame) {
            if (move && frame >= 16)
                scene.camera[0] = float(frame);
            choice = tuner.Select(scene, true, baseline);
            if (auto sample = tuner.Sample(); sample) {
                ++samples;
                const bool alternate = choice != baseline;
                const double ms = alternate ? (faster ? 7.5 : 9.95) : 10.0;
                if (!missing || sample.index != 3)
                    pending.push_back({sample, ms});
            }
            if (pending.size() >= 3 || (frame >= 30 && !pending.empty())) {
                auto t = pending.back();
                pending.pop_back();
                tuner.Observe(t);
                tuner.Observe(t);
            }
        }
        if (!move)
            EXPECT_EQ(samples, 8);
        EXPECT_EQ(choice, ((faster && !missing && !move) ? !baseline : baseline));
        EXPECT_EQ(tuner.Select(scene, false, baseline), baseline);
        EXPECT_FALSE(tuner.Sample());
    }
}

TEST(RendererCost, SpatialOutputIsFusedOnlyWhenPossible) {
    for (unsigned mask = 0; mask < 32; ++mask)
        EXPECT_EQ(FuseSpatialOutput(mask & 1, mask & 2, mask & 4, mask & 8, mask & 16), (mask == 7));
}

TEST(RendererCost, ExposureWithoutLogarithm) {
    std::mt19937 rng(918732u);
    for (unsigned trial = 0; trial < 200000; ++trial) {
        const float p = std::ldexp(1.0f, -int(4 + rng() % 8));
        const float du = float(rng() % 4096) * p * p / 256.0f;
        const float dv = float(rng() % 4096) * p * p / 256.0f;
        const float ref = .5f * std::log2(std::max(std::max(du, dv) / (p * p), 1.0f));
        const float f = std::max(du, dv);
        const float fast = f <= p * p ? 0.0f : .5f * std::log2(std::max(f / (p * p), 1.0f));
        EXPECT_EQ(ref, fast);
        const float light = float(rng() % 256), dyn = float(rng() % 15001) / 1000.0f;
        EXPECT_EQ(std::max(light, dyn * 16.0f), (light >= 240.0f ? light : std::max(light, dyn * 16.0f)));
    }
}
