#include "client/platform/WindowSize.hpp"

#include <gtest/gtest.h>

using perlin::ParseWindowSize;

TEST(WindowSize, ParsesWidthAndHeight) {
    const auto hd = ParseWindowSize("1920x1080");
    EXPECT_TRUE(hd.Valid());
    EXPECT_EQ(hd.width, 1920);
    EXPECT_EQ(hd.height, 1080);
    const auto upper = ParseWindowSize("640X360");
    EXPECT_TRUE(upper.Valid());
    EXPECT_EQ(upper.width, 640);
    EXPECT_EQ(upper.height, 360);
    EXPECT_TRUE(ParseWindowSize("64x64").Valid());
    EXPECT_TRUE(ParseWindowSize("16384x16384").Valid());
    EXPECT_FALSE(ParseWindowSize("").Valid());
    EXPECT_FALSE(ParseWindowSize("1920").Valid());
    EXPECT_FALSE(ParseWindowSize("1920x").Valid());
    EXPECT_FALSE(ParseWindowSize("x1080").Valid());
    EXPECT_FALSE(ParseWindowSize("63x480").Valid());
    EXPECT_FALSE(ParseWindowSize("16385x480").Valid());
    EXPECT_FALSE(ParseWindowSize("-640x480").Valid());
    EXPECT_FALSE(ParseWindowSize("640x480px").Valid());
    EXPECT_FALSE(ParseWindowSize("640 x 480").Valid());
}
