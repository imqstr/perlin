#include "client/systems/replay/ReplayTickClock.hpp"
#include "client/systems/replay/ReplayPose.hpp"
#include "util/SimClock.hpp"
#include <gtest/gtest.h>
#include <cstdlib>
#include <vector>
using namespace perlin::replay;

TEST(ReplayTickClock, TicksDoNotDependOnTheFrameRate) {
    auto run = [](double frameMs) {
        ReplayTickClock clock;
        clock.Reset(0);
        double now = 0;
        unsigned packetCount = 0;
        std::vector<unsigned> observed;
        const std::vector<double> packets{0, 1, 49, 50, 51, 95, 100, 149, 150, 201, 202, 499, 500, 999, 1000};
        size_t next = 0;
        auto advance = [&](double at) {
            clock.AdvanceTo(
                at,
                [&](double d) {
                    now += d;
                },
                [&] {
                    EXPECT_NEAR(now, 50.0 * (observed.size() + 1), 1e-7);
                    observed.push_back(packetCount);
                });
        };
        for (double target = frameMs;; target += frameMs) {
            target = std::min(target, 1000.0);
            while (next < packets.size() && packets[next] <= target) {
                advance(packets[next++]);
                ++packetCount;
            }
            advance(target);
            advance(target); // paused/repeated frames
            if (target == 1000.0)
                break;
        }
        EXPECT_EQ(observed.size(), 20);
        EXPECT_EQ(packetCount, packets.size());
        EXPECT_EQ(clock.Partial(), 0.0);
        return observed;
    };
    auto reference = run(1000.0 / 30);
    EXPECT_EQ(reference, run(1000.0 / 60));
    EXPECT_EQ(reference, run(1000.0 / 144));
    EXPECT_EQ(reference, run(1000.0 / 240));
    EXPECT_EQ(reference, run(167));
    EXPECT_EQ(reference, run(1000));
}

TEST(ReplayTickClock, PartialTicks) {
    ReplayTickClock clock;
    clock.Reset(1025);
    EXPECT_EQ(clock.Partial(), 0.5);
    double elapsedMs = 0;
    int ticks = 0;
    const auto advance = [&](double deltaMs) {
        elapsedMs += deltaMs;
    };
    const auto tick = [&] {
        ++ticks;
    };
    clock.AdvanceTo(1000, advance, tick);
    EXPECT_EQ(ticks, 0);
    EXPECT_EQ(elapsedMs, 0);
    EXPECT_EQ(clock.Partial(), 0.5);
    clock.AdvanceTo(1050, advance, tick);
    EXPECT_EQ(ticks, 1);
    EXPECT_EQ(elapsedMs, 25);
    EXPECT_EQ(clock.Partial(), 0.0);
}

TEST(ReplayTickClock, PoseInterpolation) {
    Pose a{0, 64, 0, 179, 10, true}, b{4, 66, 0, -179, 20, true};
    for (int i = 0; i <= 12; ++i) {
        auto p = InterpolateReplayPose(a, 0, b, 50, 50.0 * i / 12);
        EXPECT_NEAR(p.x, 4.0 * i / 12, 1e-5);
        EXPECT_NEAR(p.yaw, (179.0 + 2.0 * i / 12), 1e-4);
    }
    EXPECT_EQ(InterpolateReplayPose(a, 0, b, 601, 300).x, a.x);
    b.x = 100;
    EXPECT_EQ(InterpolateReplayPose(a, 0, b, 50, 25).x, a.x);
    EXPECT_FALSE(perlin::SimClock::IsVirtual());
}

TEST(ReplayTickClock, SimClockIsVirtualDuringAnExport) {
    perlin::SimClock::Advance(1000);
    EXPECT_FALSE(perlin::SimClock::IsVirtual());
    perlin::SimClock::EnterVirtual();
    EXPECT_TRUE(perlin::SimClock::IsVirtual());
    auto start = perlin::SimClock::Now();
    EXPECT_EQ(perlin::SimClock::Now(), start);
    perlin::SimClock::Advance(50);
    perlin::SimClock::Advance(-5);
    EXPECT_EQ(std::chrono::duration_cast<std::chrono::milliseconds>(perlin::SimClock::Now() - start).count(),
              50);
    perlin::SimClock::ExitVirtual();
    EXPECT_FALSE(perlin::SimClock::IsVirtual());
    const auto real = std::chrono::steady_clock::now();
    EXPECT_LT(std::chrono::abs(perlin::SimClock::Now() - real), std::chrono::seconds(1));
}
