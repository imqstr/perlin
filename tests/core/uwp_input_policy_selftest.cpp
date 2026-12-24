#include "client/platform/sdl/UwpInputPolicy.hpp"
#include <gtest/gtest.h>
#include <initializer_list>

TEST(UwpInputPolicy, PointerCapture) {
    using namespace perlin::uwp;

    for (bool requested : {false, true})
        for (bool active : {false, true})
            for (bool text : {false, true})
                for (bool touch : {false, true})
                    EXPECT_EQ(WantsRelative(requested, active, text, touch),
                              (requested && active && !text && !touch))
                        << "relative policy mismatch";
    EXPECT_FALSE(LogicalCaptured(true, false, false, false, true))
        << "failed mouse capture must stay uncaptured";
    EXPECT_TRUE(LogicalCaptured(true, false, true, false, true)) << "gamepad independent of physical capture";
    EXPECT_TRUE(LogicalCaptured(true, true, false, false, true)) << "mouse capture succeeds";
    EXPECT_FALSE(LogicalCaptured(true, true, true, true, false)) << "inactive app must release input";
    EXPECT_TRUE(LogicalCaptured(false, false, false, true, true)) << "active touch mode remains captured";
    EXPECT_FALSE(LogicalCaptured(false, true, false, false, true)) << "explicit release clears capture";
    EXPECT_EQ(PixelCoordinate(640, 1280, 3840), 1920) << "4K horizontal mapping";
    EXPECT_EQ(PixelCoordinate(360, 720, 1440), 720) << "1440p vertical mapping";
    EXPECT_EQ(PixelCoordinate(10, 0, 2160), 10) << "invalid logical size";
    EXPECT_EQ(PointerSpeed(1, 2160), 3 * PointerSpeed(1, 720)) << "controller speed scales by display extent";
    EXPECT_EQ(PointerSpeed(1, 720), 980.0f) << "reference controller speed";
    EXPECT_EQ(PointerSpeed(0.5f, 0), 490.0f) << "invalid framebuffer height uses the reference height";
    EXPECT_EQ(PointerSpeed(0.5f, -1), 490.0f);
}
