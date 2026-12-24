#include "client/systems/actor/ClassicVisuals.hpp"
#include <gtest/gtest.h>
#include <cmath>
using namespace perlin::entity::classic;
TEST(ClassicVisuals, TntScale) {
    EXPECT_EQ(TntScale(80), 1);
    EXPECT_EQ(TntScale(10), 1);
    EXPECT_NEAR(TntScale(5), 1.01875f, 1e-5f);
    EXPECT_NEAR(TntScale(0), 1.3f, 1e-5f);
    EXPECT_EQ(TntFlash(75), 0);
    EXPECT_GT(TntFlash(80), 0);
    EXPECT_GT(TntFlash(0), TntFlash(80));
    EXPECT_EQ(ArrowShake(0), 0);
    EXPECT_EQ(ArrowShake(-1), 0);
    EXPECT_LE(std::abs(ArrowShake(7)), 7);
}

TEST(ClassicVisuals, Eating) {
    const auto start = Eating(33), end = Eating(0);
    EXPECT_EQ(start.ease, 0);
    EXPECT_EQ(start.bob, 0);
    EXPECT_EQ(end.ease, 1);
    EXPECT_GT(Eating(16).ease, .99f);
    EXPECT_EQ(Eating(32).ease, 0);
}
