#include "client/systems/player/Targeting.hpp"
#include <gtest/gtest.h>
#include <limits>
using namespace perlin;
TEST(Targeting, PickRangeDependsOnTheInput) {
    EXPECT_EQ(PickRange(false, 1), double(5.7f)) << "mouse block range is binary32 5.7";
    EXPECT_EQ(PickRange(true, 1), double(5.7f)) << "creative mouse follows the input-mode branch";
    EXPECT_EQ(PickRange(false, 3), double(5.6f)) << "controller block range";
    EXPECT_EQ(PickRange(true, 2), 12) << "creative touch block range";
    EXPECT_EQ(PickRange(true, 4), 12) << "motion controller takes the game-mode branch";
    EXPECT_EQ(PickRange(false, 4), double(6.7f));
    EXPECT_EQ(EntityPickRange(false), 3) << "separate entity caps";
    EXPECT_EQ(EntityPickRange(true), 7);
}

TEST(Targeting, ViewVectorFollowsTheCamera) {
    const glm::vec3 east = targeting::ViewVector(90.0f, 0.0f);
    EXPECT_EQ(east.z, 1.0f) << "camera yaw 90 looks along +z";
    EXPECT_EQ(east.y, 0.0f);
    EXPECT_LT(std::fabs(east.x), 1e-7f);
    for (const float yaw : {-123.4f, 0.0f, 37.5f, 179.9f})
        for (const float pitch : {-61.25f, 0.0f, 12.3f, 89.0f}) {
            const glm::vec3 v = targeting::ViewVector(yaw, pitch);
            const double yr = yaw * 3.141592653589793 / 180.0, pr = pitch * 3.141592653589793 / 180.0;
            EXPECT_NEAR(v.x, std::cos(yr) * std::cos(pr), 2e-4)
                << "sine-table view vector follows the camera";
            EXPECT_NEAR(v.y, std::sin(pr), 2e-4);
            EXPECT_NEAR(v.z, std::sin(yr) * std::cos(pr), 2e-4);
        }
}

TEST(Targeting, EntityLimitIncludesTheRadius) {
    EXPECT_TRUE(targeting::EntityBeforeLimit(2.899f, 3)) << "survival inside native boundary";
    EXPECT_FALSE(targeting::EntityBeforeLimit(2.9f, 3)) << "strict hit-plus-radius boundary";
    EXPECT_FALSE(targeting::EntityBeforeLimit(3.5, 3)) << "no block reach for PvP";
    EXPECT_FALSE(targeting::EntityBeforeLimit(1.95, 2)) << "block occlusion has no extra allowance";
}

TEST(Targeting, RayHitsThePaddedBox) {
    double t;
    int face;
    const double p = targeting::PickRadius;

    EXPECT_TRUE(targeting::RayBox({0.35, 1.62, 0}, {0, 0, 1}, {-0.3 - p, -p, 2.7 - p},
                                  {0.3 + p, 1.8 + p, 3.3 + p}, 3, t, face))
        << "native pick padding";
    EXPECT_FALSE(targeting::RayBox({0.401, 1.62, 0}, {0, 0, 1}, {-0.3 - p, -p, 2.7 - p},
                                   {0.3 + p, 1.8 + p, 3.3 + p}, 3, t, face))
        << "outside pick padding";
    EXPECT_TRUE(targeting::RayBox({0, 1.62, 0}, {0, 0, 1}, {-0.3 - p, -p, 2.7 - p},
                                  {0.3 + p, 1.8 + p, 3.3 + p}, 3, t, face))
        << "in-range player";
    EXPECT_TRUE(targeting::EntityBeforeLimit(t, 3));
}
