#include "client/systems/input/Zoom.hpp"
#include <gtest/gtest.h>
#include <cmath>
using namespace perlin;

TEST(Zoom, CinematicRelease) {
    ZoomSettings settings;
    settings.inSeconds = settings.outSeconds = 0.0f;
    settings.level = 0.25f;
    Zoom zoom(settings);

    // With no elapsed frame time, all scaled motion stays in the smoothing pool.
    const auto held = zoom.Update(0.0f, true, 0.0f, {8.0f, -4.0f});
    EXPECT_TRUE(zoom.Active());
    EXPECT_EQ(held.yaw, 0.0f);
    EXPECT_EQ(held.pitch, 0.0f);
    const auto released = zoom.Update(0.0f, false, 0.0f, {1.0f, 2.0f});
    EXPECT_FALSE(zoom.Active());
    EXPECT_NEAR(released.yaw, 3.0f, 1e-5f);
    EXPECT_NEAR(released.pitch, 1.0f, 1e-5f);
    const auto next = zoom.Update(0.016f, false, 0.0f, {});
    EXPECT_EQ(next.yaw, 0.0f);
    EXPECT_EQ(next.pitch, 0.0f);
}

TEST(Zoom, ReturnsToTheBaseView) {
    ZoomSettings cfg;
    Zoom zoom(cfg);
    for (float base : {70.f, 90.f, 45.f, 110.f}) {
        for (int frame = 0; frame < 60; ++frame)
            zoom.Update(0.005f, true, 0, {1, 0});
        const float ratio = std::tan(zoom.Fov(base) * 0.00872664626f) / std::tan(base * 0.00872664626f);
        EXPECT_NEAR(ratio, cfg.level, 1e-5f);
        for (int frame = 0; frame < 60; ++frame)
            zoom.Update(0.005f, false, 0, {});
        EXPECT_EQ(zoom.Fov(base), base);
    }
}

TEST(Zoom, KeepsItsLevelBetweenPresses) {
    ZoomSettings cfg;
    cfg.resetOnPress = false;
    cfg.level = 1;
    cfg.inSeconds = cfg.outSeconds = 0;
    Zoom retained(cfg);
    retained.Update(0.01f, true, 0, {});
    EXPECT_LT(retained.Fov(80), 76);
    retained.Update(0.01f, false, 0, {});
    cfg.level = 0.25f;
    retained.SetConfig(cfg);
    retained.Update(0.01f, true, 0, {});
    EXPECT_LT(retained.Fov(80), 25);
    retained.Update(0.01f, true, -100, {});
    for (int i = 0; i < 60; ++i)
        retained.Update(0.01f, true, 0, {});
    EXPECT_LT(retained.Fov(80), 76);
}
