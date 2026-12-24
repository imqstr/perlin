#include "client/systems/player/PlayerCorrectionOffset.hpp"

#include <gtest/gtest.h>
#include <cmath>

TEST(PlayerCorrectionOffset, SettlesWithinFourTicks) {
    perlin::PlayerCorrectionOffset offset;
    offset.Correct({0, -0.465164, 0}, {0, -0.234635, 0}, {0, -0.0784, 0});
    EXPECT_LE(std::abs(offset.Sample(0.0).y + 0.234635), 1e-8)
        << "Wrong correction offsets at the retained frame endpoints";
    EXPECT_LE(std::abs(offset.Sample(1.0).y + 0.465164), 1e-8);
    for (int tick = 0; tick < 4; ++tick)
        offset.Tick();
    EXPECT_EQ(offset.Sample(0.0).y, 0) << "A SkyWars-sized correction should settle within four ticks";
    EXPECT_EQ(offset.Sample(1.0).y, 0);
}

TEST(PlayerCorrectionOffset, LargeOffsetsAreBounded) {
    perlin::PlayerCorrectionOffset offset;

    offset.Correct({0, 8, 0}, {0, 6, 0}, {0, -0.08, 0});
    EXPECT_EQ(offset.Sample(0.0).y, 4) << "Large presentation offsets should be bounded";
    EXPECT_EQ(offset.Sample(1.0).y, 4);
}
