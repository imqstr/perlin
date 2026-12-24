#include "client/ui/Hud.hpp"
#include "client/ui/HudData.hpp"

#include <gtest/gtest.h>

using namespace perlin::ui;

class HudTextBackgroundTest : public testing::Test {
protected:
    HudTextBackgroundTest() {
        state.title = "VICTORY!";
        state.subtitle = "You were the last player standing!";
        state.titleAlpha = 0.75f;
        state.actionBar = "Action bar";
        state.actionBarAlpha = 0.5f;
        state.itemName = "Chest";
        state.itemNameAlpha = 1.0f;
    }
    HudState state;
    HudData data{state};
};

TEST_F(HudTextBackgroundTest, TextBackgroundOpacity) {
    using namespace perlin::ui;

    perlin::json::Value value;
    EXPECT_TRUE(data.Global("#hud_text_background_alpha", value));
    EXPECT_TRUE(value.IsNumber());
    EXPECT_EQ(value.NumberOr(), 0);
    EXPECT_TRUE(data.Global("#objective_background_opacity", value));
    EXPECT_TRUE(value.IsNumber());
    EXPECT_EQ(value.NumberOr(), 0.3);
    EXPECT_TRUE(data.Global("#scoreboard_objective_background_opacity", value));
    EXPECT_TRUE(value.IsNumber());
    EXPECT_EQ(value.NumberOr(), 0.4);
}

TEST_F(HudTextBackgroundTest, Sidebar) {
    using namespace perlin::ui;

    perlin::json::Value value;
    state.sidebarVisible = true;
    state.sidebar = {{"0:00", 0}, {"ping", 1}};
    EXPECT_EQ(data.Factory("player_list_factory").size(), 2);
    state.sidebar.erase(state.sidebar.begin());
    EXPECT_TRUE(data.Global("#scoreboard_sidebar_size", value));
    EXPECT_EQ(value.NumberOr(), 1);
    EXPECT_EQ(data.Factory("player_list_factory").size(), 1);
    EXPECT_TRUE(data.CollectionValue("scoreboard_players", 0, "#player_name_sidebar", value));
    EXPECT_EQ(value.StringOrEmpty(), "ping");
    EXPECT_FALSE(data.CollectionValue("scoreboard_players", 1, "#player_name_sidebar", value));
    EXPECT_TRUE(data.Global("#helper_description", value));
    EXPECT_TRUE(value.StringOrEmpty().empty());
}

TEST_F(HudTextBackgroundTest, HelperDescription) {
    using namespace perlin::ui;

    perlin::json::Value value;
    state.aimsAtEntity = true;
    EXPECT_TRUE(data.Global("#helper_description", value));
    EXPECT_EQ(value.StringOrEmpty(), "hudScreen.tooltip.hit");
    EXPECT_TRUE(data.Global("#title_alpha", value));
    EXPECT_EQ(value.NumberOr(), state.titleAlpha);
    EXPECT_TRUE(data.Global("#hud_title_text_string", value));
    EXPECT_EQ(value.StringOrEmpty(), state.title);
    EXPECT_TRUE(data.Global("#hud_subtitle_text_string", value));
    EXPECT_EQ(value.StringOrEmpty(), state.subtitle);
    EXPECT_TRUE(data.Global("#actionbar_alpha", value));
    EXPECT_EQ(value.NumberOr(), state.actionBarAlpha);
}

TEST_F(HudTextBackgroundTest, TitlesActionBarAndItemName) {
    using namespace perlin::ui;
    const auto titles = data.Factory("hud_title_text_factory");
    ASSERT_EQ(titles.size(), 1);
    EXPECT_EQ(titles.front().vars.at("$title_alpha").NumberOr(), 0);
    EXPECT_FALSE(titles.front().vars.at("$show_text_background").BoolOr());
    EXPECT_TRUE(titles.front().vars.at("$title_shadow").BoolOr());
    const auto action = data.Factory("hud_actionbar_text_factory");
    ASSERT_EQ(action.size(), 1);
    EXPECT_EQ(action.front().vars.at("$actionbar_text_background_alpha").NumberOr(), 0);
    const auto item = data.Factory("item_text_factory");
    ASSERT_EQ(item.size(), 1);
    EXPECT_FALSE(item.front().vars.at("$show_text_background").BoolOr());
    // Tips feed #tip_text, which resource packs parse (Geyser's optional pack draws its attack
    // cooldown from it), and spawn the vanilla hud_tip_text control only while they show.
    EXPECT_TRUE(data.Factory("hud_tip_text_factory").empty());
}

TEST_F(HudTextBackgroundTest, Tips) {
    using namespace perlin::ui;

    perlin::json::Value value;
    state.tipText = "geyseropt:cooldown:crs:8";
    state.tipVisible = true;
    state.tipSerial = 3;
    EXPECT_TRUE(data.Global("#tip_text", value));
    EXPECT_EQ(value.StringOrEmpty(), state.tipText);
    const auto tips = data.Factory("hud_tip_text_factory");
    ASSERT_EQ(tips.size(), 1);
    EXPECT_EQ(tips.front().id, "hud_tip_text");
    EXPECT_EQ(tips.front().identity, "tip:3");
    state.tipVisible = false;
    EXPECT_TRUE(data.Factory("hud_tip_text_factory").empty());
    EXPECT_TRUE(data.Global("#tip_text", value));
    EXPECT_EQ(value.StringOrEmpty(), state.tipText);
}

TEST_F(HudTextBackgroundTest, HotbarShowItemBinding) {
    perlin::json::Value value;
    state.hotbar[0].name = "minecraft:diamond_sword";
    state.hotbar[0].count = 1;
    state.hotbar[1] = {};

    EXPECT_TRUE(data.CollectionValue("hotbar_items", 0, "#show_item", value));
    EXPECT_TRUE(value.IsBool());
    EXPECT_TRUE(value.BoolOr());

    EXPECT_TRUE(data.CollectionValue("hotbar_items", 1, "#show_item", value));
    EXPECT_TRUE(value.IsBool());
    EXPECT_FALSE(value.BoolOr());
}

TEST_F(HudTextBackgroundTest, EnsurePerlinOverlaysRestoresMissingRenderers) {
    Node root;
    root.name = "hud_screen";
    root.path = "hud_screen";
    root.type = "panel";

    auto existing = std::make_unique<Node>();
    existing->name = "existing_debug";
    existing->path = "hud_screen/existing_debug";
    existing->type = "custom";
    existing->props.Set("renderer", perlin::json::Value(std::string("debug_renderer")));
    root.children.push_back(std::move(existing));

    EnsurePerlinOverlays(root);
    EXPECT_EQ(root.children.size(), 4u);

    auto countRenderer = [&](const char* renderer) {
        int count = 0;
        for (const auto& child : root.children) {
            const auto* prop = child->props.Find("renderer");
            if (prop && prop->StringOrEmpty() == renderer)
                ++count;
        }
        return count;
    };
    EXPECT_EQ(countRenderer("debug_renderer"), 1);
    EXPECT_EQ(countRenderer("fire_renderer"), 1);
    EXPECT_EQ(countRenderer("java_sidebar_renderer"), 1);
    EXPECT_EQ(countRenderer("subtitle_renderer"), 1);

    // Calling it again must not duplicate any overlay.
    EnsurePerlinOverlays(root);
    EXPECT_EQ(root.children.size(), 4u);
}
