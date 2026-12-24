#include <gtest/gtest.h>
#include <cmath>
#include <string>
#include <vector>
#include "client/systems/replay/Timeline.hpp"
using namespace perlin::replay;
namespace {
    TEST(Timeline, KeyBoundaries) {
        Timeline timeline;
        timeline.SetSpeed({0, 1});
        timeline.SetSpeed({49.99, 2});
        ASSERT_EQ(timeline.speed.size(), 1);
        EXPECT_EQ(timeline.speed.front().value, 2);
        timeline.SetTimeOfDay({0, 1000});
        timeline.SetTimeOfDay({50, 2000});
        ASSERT_EQ(timeline.timeOfDay.size(), 2);
        // Equal distances select the later key, including at the tolerance boundary.
        EXPECT_TRUE(timeline.RemoveNear(kTimeOfDayTrack, 25, 25));
        ASSERT_EQ(timeline.timeOfDay.size(), 1);
        EXPECT_EQ(timeline.timeOfDay.front().value, 1000);
        EXPECT_FALSE(timeline.RemoveNear(kSpeedTrack, 200, 150));

        EXPECT_TRUE(CloseKeyError("Camera", {}).empty());
        EXPECT_TRUE(CloseKeyError("Camera", {1000, 0, 50}).empty());
        const std::string error = CloseKeyError("Camera", {2000, 1040, 0, 1000});
        EXPECT_TRUE(error.starts_with("Camera keys at 1000 and 1040 ms"));
    }

    TEST(Timeline, ExportBoundaries) {
        Timeline timeline;
        timeline.SetSpeed({0, 2, Interp::Hold});
        timeline.SetSpeed({100, 1});
        EXPECT_EQ(CountExportFrames(timeline, 0, 100.01, 20), 1);
        EXPECT_EQ(CountExportFrames(timeline, 0, 100.02, 20), 2);
        const auto times = ExportTimes(timeline, 0, 200, 20, {200, -1, 100, 100.01, 100.02, 100});
        EXPECT_EQ(times, (std::vector<double>{0.15, 0, 0.05, 0.05, 0.10, 0.05}));
    }
}

TEST(Timeline, InterpolatesKeys) {
    Timeline t;
    CamKey a;
    a.tMs = 0;
    a.x = 0;
    a.yaw = 350;
    a.fov = 70;
    a.interp = Interp::Linear;
    CamKey b;
    b.tMs = 1000;
    b.x = 10;
    b.yaw = 10;
    b.fov = 90;
    t.SetCamera(b);
    t.SetCamera(a);
    ASSERT_EQ(t.camera.size(), 2);
    EXPECT_EQ(t.camera[0].tMs, 0);
    CamPose p;
    EXPECT_TRUE(t.EvaluateCamera(500, p));
    EXPECT_NEAR(p.x, 5, 1e-6);
    EXPECT_TRUE(std::fabs(p.yaw - 360) < 1e-3 || std::fabs(p.yaw) < 1e-3);
    EXPECT_NEAR(p.fov, 80, 1e-3);
    EXPECT_TRUE(t.EvaluateCamera(-5, p));
    EXPECT_EQ(p.x, 0);
    EXPECT_TRUE(t.EvaluateCamera(5000, p));
    EXPECT_EQ(p.x, 10);
    t.SetSpeed({0, 1, Interp::Linear});
    t.SetSpeed({1000, 3, Interp::Linear});
    EXPECT_NEAR(t.SpeedAt(500), 2, 1e-4);
    t.SetTimeOfDay({0, 23000, Interp::Linear});
    t.SetTimeOfDay({1000, 1000, Interp::Linear});
    float tod;
    EXPECT_TRUE(t.TimeOfDayAt(500, tod));
    EXPECT_NEAR(tod, 0, 1.0);
    Timeline u;
    EXPECT_TRUE(Timeline::FromJson(t.ToJson(), u));
    EXPECT_EQ(u.camera.size(), 2);
    EXPECT_EQ(u.speed.size(), 2);
    EXPECT_EQ(u.timeOfDay.size(), 2);
    EXPECT_EQ(CountExportFrames(Timeline{}, 0, 2000, 30), 60);
    EXPECT_TRUE(t.RemoveNear(kCameraTrack, 20));
    EXPECT_EQ(t.camera.size(), 1);
}
