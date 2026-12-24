#include "client/screen/screens/connection/WorldTransition.hpp"

#include <gtest/gtest.h>

using perlin::screen::WorldTransition;
using namespace std::chrono_literals;

TEST(WorldTransition, LastsUntilTheWorldIsReady) {
    const WorldTransition::TimePoint start{100s};

    // Without a move nothing is held, and an empty world is shown as soon as it is ready.
    WorldTransition transition;
    EXPECT_FALSE(transition.Active());
    EXPECT_FALSE(transition.HoldsPicture(start));
    EXPECT_TRUE(transition.MayShow(false, start));

    // The proxy's empty world is passed over; the real one is shown at once.
    transition.Begin(start);
    EXPECT_TRUE(transition.Active());
    EXPECT_TRUE(transition.HoldsPicture(start));
    EXPECT_FALSE(transition.MayShow(false, start + 80ms));
    EXPECT_TRUE(transition.MayShow(true, start + 80ms));

    // The way back belongs to the same move and does not extend the wait.
    transition.Begin(start + 200ms);
    EXPECT_EQ(transition.StartedAt(), start);
    EXPECT_TRUE(transition.HoldsPicture(start + WorldTransition::kHoldLimit - 1ms));
    EXPECT_FALSE(transition.HoldsPicture(start + WorldTransition::kHoldLimit));

    // A slow move is still active behind the loading screen.
    EXPECT_TRUE(transition.Active());
    EXPECT_FALSE(transition.MayShow(false, start + WorldTransition::kEmptyWorldLimit - 1ms));
    EXPECT_TRUE(transition.MayShow(false, start + WorldTransition::kEmptyWorldLimit));

    transition.End();
    EXPECT_FALSE(transition.Active());
    EXPECT_FALSE(transition.HoldsPicture(start + 210ms));
}

TEST(WorldTransition, StartsAgainAfterTheEnd) {
    const WorldTransition::TimePoint start{100s};

    // Without a move nothing is held, and an empty world is shown as soon as it is ready.
    WorldTransition transition;
    transition.Begin(start + 5s);
    EXPECT_EQ(transition.StartedAt(), start + 5s);
    EXPECT_TRUE(transition.HoldsPicture(start + 5s));
}
