#include "client/systems/renderer/gpu/device/SurfaceResizeState.hpp"

#include <gtest/gtest.h>
#include <cstdint>

using namespace perlin::gpu;
using Action = SurfaceResizeState::Action;

class SurfaceResizeTest : public testing::Test {
protected:
    SurfaceResizeState state;
    const SurfaceExtent original{1280, 720}, wide{1920, 1080};
};

TEST_F(SurfaceResizeTest, PlansTheNextStep) {
    EXPECT_EQ(state.Plan(original, true, false, false, true), Action::Recreate) << "initial missing chain";
    state.Complete(original, true);
    EXPECT_TRUE(state.ReadyFor(original)) << "initial chain ready";
    EXPECT_EQ(state.Plan(original, true, true, false, true), Action::Keep)
        << "unchanged window does not resize";
    EXPECT_EQ(state.Plan(wide, true, true, false, true), Action::Resize) << "live resize";
    state.Complete(wide, false);
    EXPECT_FALSE(state.ReadyFor(wide)) << "failed resize must not commit size";
    EXPECT_EQ(state.Plan(wide, true, true, false, true), Action::Recreate)
        << "retry failed resize at boundary";
    state.Complete(wide, false);
    EXPECT_EQ(state.Plan(wide, true, false, false, true), Action::Recreate)
        << "failed recreation remains pending";
    state.Complete(wide, true);
    EXPECT_TRUE(state.ReadyFor(wide)) << "successful retry ready";
    EXPECT_EQ(state.Plan({0, 0}, false, true, false, true), Action::Suspend) << "minimize zero extent";
    EXPECT_FALSE(state.ReadyFor(wide)) << "no generated frame while minimized";
    EXPECT_EQ(state.Plan(wide, false, true, false, true), Action::Suspend)
        << "minimize with stale positive size";
    EXPECT_EQ(state.Plan(wide, true, true, false, true), Action::Recreate)
        << "restore same size recreates Vulkan chain";
    state.Complete(wide, true);
    EXPECT_EQ(state.Plan(wide, true, true, true, true), Action::Recreate) << "native window replacement";
    state.Complete(wide, true);
    state.Acquired(false, true);
    EXPECT_FALSE(state.ReadyFor(wide)) << "out of date Vulkan image invalidates present";
    EXPECT_EQ(state.Plan(wide, true, true, false, true), Action::Recreate)
        << "recover at next frame, not inside failed frame";
    state.Complete(wide, true);
    for (int n = 2; n <= 8; ++n) {
        state.Acquired(false, true);
        EXPECT_EQ(state.Plan(wide, true, true, false, true), (n == 8 ? Action::Recreate : Action::Keep))
            << "bounded acquire retry frequency";
    }
    state.Complete(wide, true);
    state.Acquired(true, true);
    EXPECT_EQ(state.Failures(), 0) << "good acquisition resets failure count";
    EXPECT_TRUE(state.ReadyFor(wide));
    state.RequireRecreate();
    EXPECT_EQ(state.Plan(wide, true, true, false, true), Action::Recreate) << "deferred present mode change";
    state.Complete(wide, true);
    for (uint32_t i = 1; i <= 10000; ++i) {
        const SurfaceExtent e{640 + i % 1600, 360 + i % 900};
        EXPECT_EQ(state.Plan(e, true, true, false, true), Action::Resize) << "rapid resize request";
        const bool success = (i % 19 != 0);
        state.Complete(e, success);
        if (!success) {
            EXPECT_EQ(state.Plan(e, true, true, false, true), Action::Recreate) << "rapid resize recovery";
            state.Complete(e, true);
        }
        EXPECT_TRUE(state.ReadyFor(e)) << "rapid resize commits new request";
        EXPECT_EQ(state.Plan(e, true, true, false, true), Action::Keep)
            << "no repeated resize for unchanged request";
    }
}

TEST_F(SurfaceResizeTest, FramesMatchTheirSurface) {
    EXPECT_TRUE(SurfaceFrameMatches(original, original, true, true)) << "matching image and depth";
    EXPECT_FALSE(SurfaceFrameMatches(original, wide, true, true)) << "late acquired extent mismatch rejected";
    EXPECT_FALSE(SurfaceFrameMatches(wide, wide, false, true)) << "missing depth attachment rejected";
    EXPECT_FALSE(SurfaceFrameMatches(wide, wide, true, false)) << "format mismatch rejected";
    EXPECT_FALSE(SurfaceFrameMatches({0, 0}, {0, 0}, true, true)) << "zero-sized frame rejected";
}

TEST_F(SurfaceResizeTest, OtherBackendsSuspend) {
    SurfaceResizeState other;
    other.Complete(wide, true);
    EXPECT_EQ(other.Plan(wide, false, true, false, false), Action::Suspend) << "other backend minimized";
    EXPECT_EQ(other.Plan(wide, true, true, false, false), Action::Keep)
        << "other backend resumes without unnecessary recreation";
}
