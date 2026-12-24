#include "client/systems/player/HeldDestroy.hpp"

#include <gtest/gtest.h>
#include <vector>

TEST(HeldDestroy, StationaryRepeatWaitsFiveTicks) {
    using perlin::helddestroy::HeldDestroy;
    using perlin::helddestroy::Target;

    const auto target = [](int x, int face = 1) {
        return Target{{x, 64, 0}, face};
    };
    std::vector<int> destroyed;
    const auto breakBlock = [&](Target block) {
        destroyed.push_back(block.cell.x);
        return true;
    };

    HeldDestroy hold;
    hold.BrokeOnPress(10, 0.0);
    hold.Sample(target(1), 0.0, false);
    for (uint64_t tick = 11; tick < 15; ++tick)
        EXPECT_FALSE(hold.Tick(tick, breakBlock)) << "stationary repeat must wait five ticks";
    EXPECT_TRUE(hold.Tick(15, breakBlock))
        << "stationary repeat breaks after 250 ms, even without another aim sample";
    EXPECT_EQ(destroyed, std::vector{1});
    EXPECT_FALSE(hold.Tick(20, breakBlock)) << "consumed aim must not be used again";
}

TEST(HeldDestroy, MovingBreaksEveryBlockPassed) {
    using perlin::helddestroy::HeldDestroy;
    using perlin::helddestroy::Target;

    const auto target = [](int x, int face = 1) {
        return Target{{x, 64, 0}, face};
    };
    std::vector<int> destroyed;
    const auto breakBlock = [&](Target block) {
        destroyed.push_back(block.cell.x);
        return true;
    };

    HeldDestroy hold;

    hold.Reset();
    destroyed.clear();
    hold.BrokeOnPress(20, 2.0);
    hold.Sample(target(2), 2.75, true);
    EXPECT_FALSE(hold.Tick(30, breakBlock)) << "the timer cannot grant an early repeat during movement";
    hold.Sample(target(2), 3.25, true);
    hold.Sample(target(2, 4), 3.5, true);
    hold.Sample(target(3), 4.25, true);
    EXPECT_TRUE(hold.Tick(31, breakBlock))
        << "a tick consumes distinct render targets and carries fractional distance";
    EXPECT_EQ(destroyed, (std::vector{2, 3}));
    hold.Sample(target(4), 5.0, true);
    EXPECT_TRUE(hold.Tick(32, breakBlock))
        << "moving repeats can break on the next tick at exactly one block";
    EXPECT_EQ(destroyed, (std::vector{2, 3, 4}));

    hold.Sample(target(5), 6.0, true);
    hold.Sample(std::nullopt, 6.25, true);
    EXPECT_TRUE(hold.Tick(33, breakBlock))
        << "aiming into air does not discard an earlier hit in the same tick";
    EXPECT_EQ(destroyed.back(), 5);
    hold.Sample(target(6), 7.0, true);
    hold.Reset();
    EXPECT_FALSE(hold.Tick(34, breakBlock)) << "reset discards buffered hits and the previous hold";
    hold.Sample(target(7), 7.25, true);
    EXPECT_TRUE(hold.Tick(35, breakBlock))
        << "a new hold that started in air can break its first acquired target";
    EXPECT_EQ(destroyed.back(), 7);

    hold.Sample(target(8), 8.25, true);
    hold.Sample(target(9), 8.5, true);
    const auto rejectFirst = [&](Target block) {
        return block.cell.x != 8 && breakBlock(block);
    };
    EXPECT_TRUE(hold.Tick(36, rejectFirst)) << "a stale or vetoed hit does not consume movement credit";
    EXPECT_EQ(destroyed.back(), 9);
    hold.Sample(target(10), 8.5, false);
    EXPECT_FALSE(hold.Tick(40, breakBlock)) << "stopping after a moving break returns to the five-tick delay";
    EXPECT_TRUE(hold.Tick(41, breakBlock));
    EXPECT_EQ(destroyed.back(), 10);

    hold.Sample(target(11), 10.5, true);
    hold.Sample(target(11, 4), 11.5, true);
    int attempts = 0;
    EXPECT_TRUE(hold.Tick(42, [&](Target block) {
        ++attempts;
        return block.face == 4;
    })) << "the latest face is used when render hits on the same block are merged";
    EXPECT_EQ(attempts, 1);
}
