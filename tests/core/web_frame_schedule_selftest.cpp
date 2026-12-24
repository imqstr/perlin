#include "client/platform/web/WebFrameSchedule.hpp"

#include <gtest/gtest.h>

using namespace perlin::web_detail;
TEST(WebFrameSchedule, PicksRefreshOrTimer) {
    EXPECT_EQ(ChooseSchedule(true, 0, false, false), (Schedule{ScheduleMode::Refresh, 1}));
    EXPECT_EQ(ChooseSchedule(false, 0, false, false), (Schedule{ScheduleMode::Immediate, 0}));
    EXPECT_EQ(ChooseSchedule(false, 0, true, false), (Schedule{ScheduleMode::Timer, 1}));
    EXPECT_EQ(ChooseSchedule(false, 120, false, false).mode, ScheduleMode::Timer);
    EXPECT_EQ(FrameCap(0, 30, true, false, false), 30);
    EXPECT_EQ(FrameCap(144, 30, true, false, false), 30);
    EXPECT_EQ(FrameCap(144, 30, false, true, false), 5);
    EXPECT_EQ(FrameCap(0, 30, false, false, false), 0);
    EXPECT_EQ(FrameCap(60, 30, true, true, true), 0);
}
