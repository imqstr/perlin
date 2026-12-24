#include "client/features/worldview/ViewClock.hpp"

#include <gtest/gtest.h>
#include <cmath>
#include <random>

TEST(ViewClock, CarriesTheRemainder) {
    using perlin::worldview::ViewClock;

    ViewClock clock;
    EXPECT_EQ(clock.advance(0.025f), 0) << "half a tick runs nothing";
    EXPECT_NEAR(clock.partialTick(), 0.5f, 1e-6f) << "half a tick is carried";
    EXPECT_EQ(clock.advance(0.025f), 1) << "the second half completes the tick";
    EXPECT_LT(clock.partialTick(), 1e-6f) << "a completed tick leaves no remainder";
    EXPECT_EQ(clock.advance(0.1f), 2) << "a long frame runs every tick it covers";
}

TEST(ViewClock, PausingChangesNothing) {
    using perlin::worldview::ViewClock;

    ViewClock clock;
    clock.advance(0.03f);
    const float before = clock.partialTick();
    EXPECT_EQ(clock.advance(0.0f), 0) << "no time changes nothing";
    EXPECT_EQ(clock.partialTick(), before);
}

TEST(ViewClock, KeepsTwentyTicksASecond) {
    using perlin::worldview::ViewClock;

    ViewClock clock;
    std::minstd_rand random(1);
    std::uniform_real_distribution<float> frame(0.001f, 0.1f);
    double seconds = 0;
    int ticks = 0;
    SCOPED_TRACE("the partial tick stays between two ticks");

    for (int i = 0; i < 100000; ++i) {
        const float dt = frame(random);
        seconds += dt;
        ticks += clock.advance(dt);
        EXPECT_GE(clock.partialTick(), 0.0f);
        EXPECT_LE(clock.partialTick(), 1.0f);
    }

    EXPECT_LT(std::abs(ticks + clock.partialTick() - seconds * 20.0), 0.1)
        << "the clock keeps 20 ticks a second";
}
