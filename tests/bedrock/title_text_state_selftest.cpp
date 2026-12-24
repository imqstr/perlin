#include "client/systems/multiplayer/TitleTextState.hpp"
#include <gtest/gtest.h>
#include <chrono>
using perlin::TitleTextState;
using namespace std::chrono_literals;

TEST(TitleTextState, TimesTitlesActionsAndTips) {
    TitleTextState s;
    const auto t = TitleTextState::Time{} + 10s;
    s.SetSubtitle("queued", t);
    EXPECT_EQ(s.TitleRemaining(t), 0);
    EXPECT_EQ(s.subtitle, "queued");
    s.SetTitle("main", t + 1s);
    EXPECT_EQ(s.TitleRemaining(t + 1s), 100);
    EXPECT_EQ(s.subtitle, "queued");
    s.SetSubtitle("changed", t + 2s);
    EXPECT_EQ(s.TitleRemaining(t + 2s), 80);
    EXPECT_EQ(s.subtitle, "changed");
    s.SetAction("bar", t + 2s);
    EXPECT_EQ(s.ActionRemaining(t + 2s), 60);
    EXPECT_EQ(s.TitleRemaining(t + 2s), 80);
    EXPECT_TRUE(s.Snapshot(t + 5s).actionBar.empty());
    EXPECT_EQ(s.Snapshot(t + 5s).title, "main");
    EXPECT_TRUE(s.Snapshot(t + 6s).title.empty());
    EXPECT_TRUE(s.Snapshot(t + 6s).subtitle.empty());
    s.SetTitle("next", t + 7s);
    EXPECT_TRUE(s.subtitle.empty());
    s.Durations(0, 20, 0, t + 7s);
    EXPECT_EQ(s.TitleRemaining(t + 7500ms), 10);
    s.SetAction("independent", t + 7s);
    s.Clear(t + 7500ms);
    EXPECT_EQ(s.TitleRemaining(t + 7500ms), 0);
    EXPECT_EQ(s.ActionRemaining(t + 7500ms), 50);
    s.SetSubtitle("pending", t + 8s);
    s.Reset(t + 8s);
    EXPECT_TRUE(s.subtitle.empty());
    EXPECT_EQ(s.Total(), 100);
    s.Durations(-1, 0, 0, t + 9s);
    EXPECT_EQ(s.fadeIn, 10);
    EXPECT_EQ(s.stay, 0);
    EXPECT_EQ(s.fadeOut, 0);
    const auto first = s.Snapshot(t + 9s);
    for (int i = 0; i < 40; ++i)
        s.SetTitle(std::to_string(i), t + 9s);
    EXPECT_FALSE(first.recentTitles);
    ASSERT_TRUE(s.recentTitles);
    EXPECT_EQ(s.recentTitles->size(), 32);
    EXPECT_EQ(s.recentTitles->front(), "8");
    EXPECT_EQ(s.recentTitles->back(), "39");
    const auto burst = s.Snapshot(t + 9s);
    s.Clear(t + 9s);
    EXPECT_FALSE(s.recentTitles);
    ASSERT_TRUE(burst.recentTitles);
    EXPECT_EQ(burst.recentTitles->size(), 32);
    s.SetTip("geyseropt:cooldown:crs:8", t + 10s);
    EXPECT_EQ(s.TipRemaining(t + 10s), 40);
    EXPECT_TRUE(s.actionBar.empty());
    EXPECT_TRUE(s.title.empty());
    EXPECT_EQ(s.Snapshot(t + 12s).TipRemaining(t + 12s), 0);
    EXPECT_EQ(s.Snapshot(t + 12s).tip, "geyseropt:cooldown:crs:8");
}
