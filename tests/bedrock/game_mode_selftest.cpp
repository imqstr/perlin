#include "world/level/GameMode.hpp"

#include <gtest/gtest.h>

using namespace perlin::session;

TEST(GameMode, MatchesTheProtocol) {
    // Include unknown values on both sides of the documented wire range.
    for (int player = -2; player <= 9; ++player) {
        for (int world = -2; world <= 9; ++world) {
            const auto resolved =
                resolveGameMode(static_cast<GameMode>(player), static_cast<GameMode>(world));
            const int expected = player != 5 ? player : world == 5 ? 0 : world;
            EXPECT_EQ(static_cast<int>(resolved), expected) << "player " << player << ", world " << world;
            EXPECT_EQ(spectatorMode(resolved), (expected == 3 || expected == 4 || expected == 6));
        }
    }
}
