#include "client/platform/sdl/StartupWindowPolicy.hpp"
#include "client/systems/renderer/gpu/device/StartupFrameRecovery.hpp"

#include <gtest/gtest.h>
#include <chrono>

namespace {
    TEST(WindowsStartup, WindowPlan) {
        using namespace perlin::display;
        auto plan = PlanStartupWindow(false, false, false, true, {true, false, true});
        EXPECT_TRUE(plan.show) << "explicit initial show";
        EXPECT_FALSE(plan.restore);
        EXPECT_FALSE(plan.center);
        plan = PlanStartupWindow(false, false, false, true, {false, false, true});
        EXPECT_TRUE(plan.show) << "recover hidden native HWND";
        EXPECT_FALSE(plan.restore);
        plan = PlanStartupWindow(false, false, false, true, {true, true, false});
        EXPECT_TRUE(plan.show) << "restore and recenter launcher-minimized window";
        EXPECT_TRUE(plan.restore);
        EXPECT_TRUE(plan.center);
        plan = PlanStartupWindow(false, false, false, true, {true, false, false});
        EXPECT_TRUE(plan.show) << "recenter entirely offscreen window";
        EXPECT_TRUE(plan.center);
        EXPECT_FALSE(plan.restore);
        plan = PlanStartupWindow(true, false, false, true, {false, true, false});
        EXPECT_FALSE(plan.show) << "explicit hidden launch remains hidden";
        EXPECT_FALSE(plan.restore);
        EXPECT_FALSE(plan.center);
        plan = PlanStartupWindow(false, true, false, true, {false, true, false});
        EXPECT_FALSE(plan.show) << "headless never shows window";
        EXPECT_FALSE(plan.restore);
        EXPECT_FALSE(plan.center);
        plan = PlanStartupWindow(false, false, true, false, {true, true, false});
        EXPECT_FALSE(plan.show) << "do not restore a user-minimized window";
        EXPECT_FALSE(plan.restore);
        EXPECT_FALSE(plan.center);
        plan = PlanStartupWindow(false, false, false, false, {false, false, true});
        EXPECT_TRUE(plan.show) << "retry a window not shown on initial call";
        plan = PlanStartupWindow(false, false, true, false, {false, false, true});
        EXPECT_TRUE(plan.show) << "recover a window hidden by renderer startup";
        EXPECT_FALSE(plan.restore);
        plan = PlanStartupWindow(false, false, true, false, {true, false, true});
        EXPECT_FALSE(plan.show) << "do not raise a healthy window again";
        EXPECT_FALSE(plan.restore);
        EXPECT_FALSE(plan.center);
    }

    TEST(WindowsStartup, FrameRecovery) {
        using namespace perlin::gpu;
        using namespace std::chrono_literals;
        using Recovery = StartupFrameRecovery;
        using Action = Recovery::Action;
        const auto start = Recovery::Clock::time_point{};
        Recovery recovery;
        EXPECT_EQ(recovery.Observe(false, true, start), Action::FirstMiss) << "first missed frame recorded";
        EXPECT_EQ(recovery.Observe(false, true, start + 1999ms), Action::None) << "no immediate recreate";
        EXPECT_EQ(recovery.Observe(false, true, start + 2s), Action::Recreate) << "first bounded retry";
        EXPECT_EQ(recovery.Observe(false, true, start + 7999ms), Action::None) << "retry backoff";
        EXPECT_EQ(recovery.Observe(false, true, start + 8s), Action::Recreate) << "second bounded retry";
        EXPECT_EQ(recovery.Observe(false, true, start + 14s), Action::Report) << "report persistent failure";
        EXPECT_EQ(recovery.Observe(false, true, start + 60s), Action::None) << "no unbounded recreations";
        EXPECT_EQ(recovery.Observe(true, true, start + 61s), Action::None)
            << "stop recovery after submission";
        EXPECT_TRUE(recovery.Complete());
        EXPECT_EQ(recovery.Observe(false, true, start + 90s), Action::None) << "normal loop unaffected";
        Recovery minimized;
        EXPECT_EQ(minimized.Observe(false, false, start), Action::None)
            << "no work while hidden or minimized";
        EXPECT_EQ(minimized.Observe(false, true, start + 10s), Action::FirstMiss)
            << "start on actual drawable";
        EXPECT_EQ(minimized.Observe(false, false, start + 11s), Action::None) << "pause on minimize";
        EXPECT_EQ(minimized.Observe(false, true, start + 40s), Action::FirstMiss)
            << "new observation interval after restore";
        EXPECT_EQ(minimized.Observe(false, true, start + 41s), Action::None)
            << "hidden time does not consume timeout";
        Recovery healthy;
        EXPECT_EQ(healthy.Observe(true, true, start), Action::None) << "healthy startup does not retry";
        EXPECT_TRUE(healthy.Complete());

        Recovery interrupted;
        EXPECT_EQ(interrupted.Observe(false, true, start), Action::FirstMiss) << "startup without a frame";
        EXPECT_EQ(interrupted.Observe(false, true, start + 2s), Action::Recreate) << "retry before hide";
        EXPECT_EQ(interrupted.Observe(false, false, start + 5s), Action::None) << "hide during backoff";
        EXPECT_EQ(interrupted.Observe(false, true, start + 30s), Action::None) << "restore keeps retry count";
        EXPECT_EQ(interrupted.Observe(false, true, start + 35999ms), Action::None) << "restart full backoff";
        EXPECT_EQ(interrupted.Observe(false, true, start + 36s), Action::Recreate)
            << "last retry after restore";
        EXPECT_EQ(interrupted.Observe(false, true, start + 42s), Action::Report)
            << "one failure after restore";
        EXPECT_EQ(interrupted.Observe(false, true, start + 48s), Action::None) << "no duplicate report";
    }
}
