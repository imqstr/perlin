#include "client/ui/SceneKit.hpp"
#include "client/ui/GuiScale.hpp"
#include "client/ui/BackdropPolicy.hpp"

#include <gtest/gtest.h>

using namespace perlin::ui;
TEST(JavaGuiBackdrop, CoversTheScreen) {
    for (auto theme : {Theme::Inventory, Theme::Chest, Theme::Creative}) {
        for (float w : {240.f, 426.f, 1280.f})
            for (float h : {200.f, 360.f, 720.f}) {
                SceneDoc doc;
                doc.scene.theme = theme;
                SceneBuilder builder(doc.scene.nodes);
                kit::ContainerBackdrop(builder, w, h);
                kit::Rect(builder, 20, 20, 176, 166, "#c6c6c6ff", "2", {}, "panel");
                const auto& nodes = doc.scene.nodes;
                ASSERT_EQ(nodes.size(), 2);
                EXPECT_EQ(nodes.front().kind, SceneNode::Gradient);
                EXPECT_EQ(nodes.front().id, "dim");
                EXPECT_EQ(nodes.front().x, 0);
                EXPECT_EQ(nodes.front().y, 0);
                EXPECT_EQ(nodes.front().w, w);
                EXPECT_EQ(nodes.front().h, h);
                EXPECT_EQ(nodes.front().decorator, "vertical-gradient(#101010c0 #101010d0)");
                EXPECT_EQ(nodes.back().id, "panel");
                EXPECT_EQ(nodes.back().z, "2");
            }
    }
}

TEST(JavaGuiBackdrop, GuiExtentsRoundUp) {
    EXPECT_EQ(ScaledGuiExtent(1281, 3), 427);
    EXPECT_EQ(ScaledGuiExtent(721, 3), 241);
    for (int scale = 1; scale <= 8; ++scale)
        for (int pixels : {0, 1, 319, 720, 721, 1280, 1281, 3840}) {
            const int extent = ScaledGuiExtent(pixels, scale);
            EXPECT_GE(extent * scale, pixels);
            EXPECT_TRUE(pixels == 0 || (extent - 1) * scale < pixels);
        }
}

TEST(JavaGuiBackdrop, HudTextBackdrops) {
    EXPECT_TRUE(IsHudTextBackdrop("title_background", "hud/hud_title_text"));
    EXPECT_TRUE(IsHudTextBackdrop("background", "hud/hud_title_text/subtitle"));
    EXPECT_TRUE(IsHudTextBackdrop("actionbar_bg", "hud"));
    EXPECT_TRUE(IsHudTextBackdrop("item_name_background", "hud"));
    EXPECT_FALSE(IsHudTextBackdrop("scoreboard_background", "hud"));
    EXPECT_FALSE(IsHudTextBackdrop("title_background", "hud/scoreboard"));
    EXPECT_FALSE(IsHudTextBackdrop("objective_title_bg", "hud"));
    EXPECT_FALSE(IsHudTextBackdrop("chat_background", "hud/chat"));
    EXPECT_FALSE(IsHudTextBackdrop("item_text_background", "hud/chat/messages"));
    EXPECT_FALSE(IsHudTextBackdrop("debug_background", "hud/debug"));
    EXPECT_FALSE(IsHudTextBackdrop("subtitle_background", "hud/sound_subtitles"));
    EXPECT_FALSE(IsHudTextBackdrop("title_background", "hud/boss_bar"));
    EXPECT_FALSE(IsHudTextBackdrop("heart_background", "hud/health"));
    EXPECT_FALSE(IsHudTextBackdrop("hotbar_background", "hud/hotbar"));
}
