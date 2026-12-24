#include "client/systems/player/MotionReplay.hpp"
#include <gtest/gtest.h>
#include <array>

using perlin::player_movement::MotionReplayIndex;

namespace {
    struct Record {
        uint64_t tick;
    };

    std::array<Record, 200> continuousHistory() {
        std::array<Record, 200> history{};
        for (size_t i = 0; i < history.size(); ++i)
            history[i].tick = 1000 + i;
        return history;
    }
}

TEST(MotionReplay, StartsAfterTheStampInsideTheWindow) {
    const auto history = continuousHistory();
    EXPECT_EQ(MotionReplayIndex(history, 40, 1000), 161);
    EXPECT_EQ(MotionReplayIndex(history, 40, 1160), 161);
    EXPECT_EQ(MotionReplayIndex(history, 40, 1197), 198);
    EXPECT_EQ(MotionReplayIndex(history, 40, 1199), 200);
    EXPECT_EQ(MotionReplayIndex(history, 40, 1200), 200);
    EXPECT_EQ(MotionReplayIndex(history, 0, 1197), 200);
    EXPECT_EQ(MotionReplayIndex(history, -1, 1197), 200);
    EXPECT_EQ(MotionReplayIndex(history, 1, 1197), 200);
    EXPECT_EQ(MotionReplayIndex(history, 500, 989), 1);
    EXPECT_EQ(MotionReplayIndex(history, 40, 0), 200);
}

TEST(MotionReplay, RefusesToReplayOverAGap) {
    auto history = continuousHistory();
    history.back().tick = 1200;
    // Even if the first pair exists, replaying over a subsequent gap would lose a tick of travel.
    EXPECT_EQ(MotionReplayIndex(history, 40, 1197), 200);
    EXPECT_EQ(MotionReplayIndex(history, 40, 1198), 200);
    EXPECT_EQ(MotionReplayIndex(history, 40, 1199), 200);
}

TEST(MotionReplay, IgnoresAGapBeforeTheStamp) {
    auto history = continuousHistory();
    history[196].tick = 1195;
    // A duplicate or missing tick before the impulse does not invalidate newer, continuous inputs.
    EXPECT_EQ(MotionReplayIndex(history, 40, 1194), 200);
    EXPECT_EQ(MotionReplayIndex(history, 40, 1197), 198);
}

TEST(MotionReplay, HasNothingToReplayWithoutHistory) {
    EXPECT_EQ(MotionReplayIndex(std::array<Record, 0>{}, 40, 5), 0);
}
