#include "client/systems/renderer/FrameGenPacer.hpp"
#include "client/systems/renderer/gpu/passes/FrameGenQuality.hpp"

#include <gtest/gtest.h>
#include <chrono>
#include <cmath>
#include <limits>
#include <thread>
#include <vector>

using namespace perlin;
using Clock = FrameGenPacer::Clock;
using namespace std::chrono_literals;

TEST(FramegenPacer, BudgetForCheapFollowups) {
    static_assert(!gpu::FrameGenHistoryUsable(true, true, false));
    static_assert(gpu::FrameGenHistoryUsable(true, false, true));
    static_assert(gpu::FrameGenHistoryUsable(false, true, false));
    static_assert(!gpu::FrameGenHistoryUsable(false, false, false));
    using P = FrameGenPacer;
    EXPECT_EQ(P::BudgetTotal(4, 10, 2.4, 0, 0, 0.4), 4) << "reuse flow for cheap followups";
    EXPECT_EQ(P::BudgetTotal(4, 10, 2.4, 0, 0, 1.2), 2) << "reject unaffordable followups";
}

TEST(FramegenPacer, QueuePressurePausesCaptures) {
    using P = FrameGenPacer;
    P p;
    for (int i = 0; i < 4; ++i)
        p.RealFrame(Clock::now(), 1, 10);
    p.ObserveGeneratedGpuMs(2.4);
    p.ObserveGeneratedGpuMs(.4, true);
    EXPECT_EQ(p.RecommendTotal(4, 0), 4) << "delayed GPU samples retain pass identity";
    p.RealFrame(Clock::now(), 4, 40);
    EXPECT_FALSE(p.Pump(Clock::now(), [](int, int, double) {
        return true;
    })) << "skip generation on isolated hitch";
    for (int i = 0; i < 3; ++i) {
        p.RealFrame(Clock::now(), 2, 10);
        p.Pump(
            Clock::now(),
            [](int, int, double) {
                return true;
            },
            [] {
                return false;
            });
    }
    EXPECT_EQ(p.RecommendTotal(2, 0), 1) << "queue pressure pauses captures";
    EXPECT_FALSE(p.CaptureHistory(1));
}

TEST(FramegenPacer, BudgetPerMultiplier) {
    using P = FrameGenPacer;
    EXPECT_EQ(P::BudgetTotal(2, 2.5, 0.9, 0), 2) << "400 FPS can afford a 0.9ms synthesis";
    EXPECT_EQ(P::BudgetTotal(4, 2.5, 0.4, 0), 4) << "400 FPS can afford three inexpensive syntheses";
    EXPECT_EQ(P::BudgetTotal(2, 2.5, 2.5, 0), 1) << "no synthesis when it costs a real frame";
    EXPECT_EQ(P::BudgetTotal(2, 1.25, 0.4, 0), 2) << "800 FPS can afford lightweight synthesis";
    EXPECT_EQ(P::BudgetTotal(4, 5.0, 0.2, 144), 1) << "skip when real frames fill VSync display";
    EXPECT_EQ(P::BudgetTotal(4, 16.7, 0.7, 144), 3) << "fill 144 Hz from 60 real FPS";
    EXPECT_EQ(P::BudgetTotal(4, 16.7, 0.7, 0), 4) << "unlimited mode permits 4x";
    EXPECT_EQ(P::BudgetTotal(4, 16.7, 3.0, 0), 2) << "moderate cost permits 2x";
    EXPECT_EQ(P::BudgetTotal(4, 16.7, 8.0, 0), 1) << "reject expensive synthesis";
    EXPECT_EQ(P::BudgetTotal(4, 70.0, 0.2, 0), 1) << "reject very low real FPS";
    EXPECT_EQ(P::BudgetTotal(4, 50.0, 2.0, 0), 3) << "allow generation on slower GPUs";
    EXPECT_EQ(P::BudgetTotal(4, 16.7, 0.7, 60), 1) << "VSync display is already filled";
    EXPECT_EQ(P::BudgetTotal(4, 5.0, 0.7, 144, 60), 3) << "real cap idle time is available for generation";
    EXPECT_EQ(P::BudgetTotal(4, 5.0, 2.0, 0, 60), 4) << "capped idle time funds expensive generation";
    EXPECT_EQ(P::BudgetTotal(4, std::numeric_limits<double>::quiet_NaN(), 0.7, 144), 1)
        << "nonfinite timing rejected";
}

TEST(FramegenPacer, WarmupUsesRealFramesOnly) {
    using P = FrameGenPacer;
    for (int multiplier = 2; multiplier <= 4; ++multiplier) {
        P p;
        EXPECT_EQ(p.RecommendTotal(multiplier, 0), 1) << "warmup uses real frames only";
        for (int i = 0; i < 4; ++i)
            p.RealFrame(Clock::now(), 1, 20);
        const int chosen = p.RecommendTotal(multiplier, 0);
        EXPECT_EQ(chosen, multiplier) << "unlimited recommendation preserves multiplier";
        const auto now = Clock::now();
        p.RealFrame(now, chosen, 20);
        int calls = 0;
        const int shown = p.Pump(now, [&](int i, int total, double phase) {
            ++calls;
            EXPECT_EQ(i, calls) << "uncapped generation preserves index and distinct phase";
            EXPECT_EQ(total, multiplier);
            EXPECT_EQ(phase, double(i) / multiplier);
            return true;
        });
        EXPECT_EQ(shown, multiplier - 1) << "all affordable generated presents counted exactly once";
        EXPECT_EQ(calls, shown);
        EXPECT_EQ(p.GeneratedShown(), uint64_t(shown));
        EXPECT_EQ(p.Pump(now,
                         [&](int, int, double) {
                             ++calls;
                             return true;
                         }),
                  0)
            << "no stale generation after cycle";
    }
}

TEST(FramegenPacer, RefusedFramesAreNotCounted) {
    using P = FrameGenPacer;
    P p;
    p.RealFrame(Clock::now(), 3, 20);
    const int shown = p.Pump(Clock::now(), [](int, int, double) {
        return false;
    });
    EXPECT_EQ(shown, 0) << "refused present is never counted";
    EXPECT_EQ(p.GeneratedShown(), 0);
    EXPECT_EQ(p.RefusedPresents(), 1);
    p.RealFrame(Clock::now(), 1, 20);
    EXPECT_EQ(p.Pump(Clock::now() + 100ms,
                     [](int, int, double) {
                         return true;
                     }),
              0)
        << "disabled generation never sleeps or presents";
}

TEST(FramegenPacer, GeneratedFramesAreSpaced) {
    using P = FrameGenPacer;
    P p;
    for (int i = 0; i < 4; ++i)
        p.RealFrame(Clock::now(), 1, 20);
    const auto anchor = Clock::now();
    p.RealFrame(anchor, 4, 20);
    std::vector<double> phases;
    std::vector<int> indices;
    const int shown = p.Pump(anchor + 100ms, [&](int index, int total, double phase) {
        EXPECT_EQ(total, 4) << "idle-window multiplier preserved";
        phases.push_back(phase);
        indices.push_back(index);
        return true;
    });
    EXPECT_EQ(shown, 3) << "spaced idle slots in order";
    EXPECT_EQ(indices, std::vector<int>({1, 2, 3}));
    EXPECT_EQ(phases, std::vector<double>({0.25, 0.5, 0.75})) << "distinct extrapolation phases";
}

TEST(FramegenPacer, BlockingBackendsCoolDown) {
    using P = FrameGenPacer;
    P p;
    for (int i = 0; i < 4; ++i)
        p.RealFrame(Clock::now(), 1, 16.7);
    const auto anchor = Clock::now();
    p.RealFrame(anchor, 4, 16.7);
    EXPECT_EQ(p.Pump(anchor,
                     [](int, int, double) {
                         std::this_thread::sleep_for(8ms);
                         return true;
                     }),
              1)
        << "blocking backend stops further synthesis";
    EXPECT_EQ(p.RecommendTotal(4, 0), 1) << "blocking backend enters cooldown";
    for (int i = 0; i < 12; ++i)
        p.RealFrame(Clock::now(), 1, 16.7);
    EXPECT_GE(p.RecommendTotal(4, 0), 2) << "retry after cooldown";
}

TEST(FramegenPacer, GpuCostReducesTheMultiplier) {
    using P = FrameGenPacer;
    P p;
    for (int i = 0; i < 4; ++i)
        p.RealFrame(Clock::now(), 1, 16.7);
    p.ObserveGeneratedGpuMs(4.0);
    EXPECT_EQ(p.RecommendTotal(4, 0), 2) << "GPU cost reduces multiplier rather than disabling it";
    p.ObserveGeneratedGpuMs(12.0);
    EXPECT_EQ(p.RecommendTotal(4, 0), 1) << "excessive GPU cost suppresses generation";
    for (int i = 0; i < 26; ++i)
        p.RealFrame(Clock::now(), 1, 16.7);
    EXPECT_EQ(p.RecommendTotal(4, 0), 2) << "stale GPU cost allows periodic probe";
    EXPECT_EQ(p.RecommendTotal(4, 60), 1) << "probe cannot override refresh ceiling";
}

TEST(FramegenPacer, BusyGpuNeverWaits) {
    using P = FrameGenPacer;
    P p;
    const auto anchor = Clock::now();
    p.RealFrame(anchor, 2, 16.7);
    int calls = 0;
    EXPECT_EQ(p.Pump(
                  anchor,
                  [](int, int, double) {
                      return true;
                  },
                  [&] {
                      ++calls;
                      return false;
                  }),
              0)
        << "uncapped busy GPU never waits or presents";
    EXPECT_EQ(calls, 1);
    EXPECT_EQ(p.BusySkips(), 1);
    const auto capped = Clock::now();
    p.RealFrame(capped, 2, 16.7);
    calls = 0;
    EXPECT_EQ(p.Pump(
                  capped + 30ms,
                  [](int, int, double) {
                      return true;
                  },
                  [&] {
                      return ++calls >= 2;
                  }),
              1)
        << "temporarily busy capped GPU retries within existing idle time";
}

TEST(FramegenPacer, MotionSearchSizes) {
    EXPECT_EQ(gpu::FrameGenSearchRadius(.0025), 8.0f) << "short high-FPS motion search";
    EXPECT_EQ(gpu::FrameGenSearchRadius(.008), 16.0f) << "medium motion search";
    EXPECT_EQ(gpu::FrameGenSearchRadius(.016), 24.0f) << "full motion search";
    static_assert(gpu::FrameGenFlowTile(1920, 1080, true) == 8);
    static_assert(gpu::FrameGenFlowTile(1920, 1080, false) == 4);
    static_assert(gpu::FrameGenFlowTile(7680, 4320, true) == 12);
}

TEST(FramegenPacer, MotionLimits) {
    using gpu::FrameGenMotionUsable;
    EXPECT_TRUE(FrameGenMotionUsable(.015, .12, 0)) << "ordinary motion usable";
    EXPECT_FALSE(FrameGenMotionUsable(0, 0, 0)) << "don't count a static duplicate as synthesis";
    EXPECT_FALSE(FrameGenMotionUsable(.5, .01, 0)) << "reject abrupt turn";
    EXPECT_FALSE(FrameGenMotionUsable(.01, 2, 0)) << "reject teleport";
    EXPECT_FALSE(FrameGenMotionUsable(.01, .01, .05)) << "reject discontinuous FOV";
    EXPECT_FALSE(FrameGenMotionUsable(0, std::numeric_limits<double>::infinity(), 0))
        << "reject invalid motion";
}

TEST(FramegenPacer, HistoryMustBeConsecutive) {
    using gpu::FrameGenMotionUsable;
    using gpu::FrameGenConsecutive;
    EXPECT_TRUE(FrameGenConsecutive(5.0, 5.0, 5.016))
        << "history captured from immediately preceding real frame";
    EXPECT_FALSE(FrameGenConsecutive(0.0, 5.0, 5.016)) << "no uninitialized history";
    EXPECT_FALSE(FrameGenConsecutive(4.9, 5.0, 5.016)) << "skip history after a missing frame";
    EXPECT_FALSE(FrameGenConsecutive(5.0, 5.0, 5.1)) << "skip history after a long stall";
    EXPECT_FALSE(FrameGenConsecutive(5.0, 5.0, 4.99)) << "reject time discontinuity";
}
