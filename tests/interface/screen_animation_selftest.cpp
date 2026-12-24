#include "client/ui/ScreenAnimation.hpp"
#include "client/systems/multiplayer/TitleTextState.hpp"
#include "client/systems/hud/EffectData.hpp"
#include <gtest/gtest.h>
#include <limits>
TEST(ScreenAnimation, LayersStayOnTheScreen) {
    using namespace perlin::ui;
    int count = 0;
    for (float w : {100.0f, 320.0f, 1920.0f})
        for (float h : {100.0f, 180.0f, 1080.0f}) {
            auto mid = SampleScreenAnimation(.5f, w, h);
            ASSERT_LE(std::abs(mid.x + mid.w * .5f - w * .5f), .001f);
            ASSERT_LE(std::abs(mid.y + mid.h * .5f - h * .5f), .001f);
            for (int i = 0; i <= 1000; ++i) {
                auto p = SampleScreenAnimation(i / 1000.f, w, h);
                ASSERT_TRUE(std::isfinite(p.x));
                ASSERT_TRUE(std::isfinite(p.y));
                ASSERT_GE(p.w, 0);
                ASSERT_LE(p.w, w);
                ASSERT_GE(p.h, 0);
                ASSERT_LE(p.h, h);
                ASSERT_GE(p.alpha, 0);
                ASSERT_LE(p.alpha, 1);
                ASSERT_FALSE(i == 1000 && p.alpha != 0);
                ++count;
            }
        }
    EXPECT_EQ(SampleScreenAnimation(std::numeric_limits<float>::quiet_NaN(), 100, 100).alpha, 0);
}

TEST(ScreenAnimation, RepeatedActionBarTextRestarts) {
    using namespace perlin::ui;
    perlin::TitleTextState text;
    auto now = perlin::TitleTextState::Clock::now();
    text.SetAction("3", now);
    auto serial = text.actionSerial;
    text.SetAction("3", now + std::chrono::seconds(1));
    EXPECT_EQ(text.actionSerial, serial + 1);
    EXPECT_EQ(text.ActionRemaining(now + std::chrono::seconds(1)), 60);
}

TEST(ScreenAnimation, EffectIcons) {
    using namespace perlin::ui;
    EffectInfo hero;
    EXPECT_TRUE(GetEffectInfo(29, hero));
    EXPECT_EQ(std::string(hero.texture), "hero_of_the_village");
}
