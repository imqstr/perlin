#include "client/ui/HudData.hpp"

#include <cstdlib>
#include <iostream>

int main() {
    using namespace perlin::ui;
    HudState state;
    state.title = "VICTORY!";
    state.subtitle = "You were the last player standing!";
    state.titleAlpha = 0.75f;
    state.actionBar = "Action bar";
    state.actionBarAlpha = 0.5f;
    state.itemName = "Chest";
    state.itemNameAlpha = 1.0f;
    HudData data(state);
    const auto check = [](bool ok) {
        if (!ok) {
            std::cerr << "HUD text backdrop regression\n";
            std::exit(1);
        }
    };
    perlin::json::Value value;
    check(data.Global("#hud_text_background_alpha", value) && value.IsNumber() && value.NumberOr() == 0);
    check(data.Global("#objective_background_opacity", value) && value.IsNumber() && value.NumberOr() == 0.3);
    check(data.Global("#scoreboard_objective_background_opacity", value) && value.IsNumber() &&
          value.NumberOr() == 0.4);
    state.sidebarVisible = true;
    state.sidebar = {{"0:00", 0}, {"ping", 1}};
    check(data.Factory("player_list_factory").size() == 2);
    state.sidebar.erase(state.sidebar.begin());
    check(data.Global("#scoreboard_sidebar_size", value) && value.NumberOr() == 1);
    check(data.Factory("player_list_factory").size() == 1);
    check(data.CollectionValue("scoreboard_players", 0, "#player_name_sidebar", value) &&
          value.StringOrEmpty() == "ping");
    check(!data.CollectionValue("scoreboard_players", 1, "#player_name_sidebar", value));
    check(data.Global("#helper_description", value) && value.StringOrEmpty().empty());
    state.aimsAtEntity = true;
    check(data.Global("#helper_description", value) && value.StringOrEmpty() == "hudScreen.tooltip.hit");
    check(data.Global("#title_alpha", value) && value.NumberOr() == state.titleAlpha);
    check(data.Global("#hud_title_text_string", value) && value.StringOrEmpty() == state.title);
    check(data.Global("#hud_subtitle_text_string", value) && value.StringOrEmpty() == state.subtitle);
    check(data.Global("#actionbar_alpha", value) && value.NumberOr() == state.actionBarAlpha);
    const auto titles = data.Factory("hud_title_text_factory");
    check(titles.size() == 1);
    check(titles.front().vars.at("$title_alpha").NumberOr() == 0);
    check(!titles.front().vars.at("$show_text_background").BoolOr());
    check(titles.front().vars.at("$title_shadow").BoolOr());
    const auto action = data.Factory("hud_actionbar_text_factory");
    check(action.size() == 1 && action.front().vars.at("$actionbar_text_background_alpha").NumberOr() == 0);
    const auto item = data.Factory("item_text_factory");
    check(item.size() == 1 && !item.front().vars.at("$show_text_background").BoolOr());
    // Tips feed #tip_text, which resource packs parse (Geyser's optional pack draws its attack
    // cooldown from it), and spawn the vanilla hud_tip_text control only while they show.
    check(data.Factory("hud_tip_text_factory").empty());
    state.tipText = "geyseropt:cooldown:crs:8";
    state.tipVisible = true;
    state.tipSerial = 3;
    check(data.Global("#tip_text", value) && value.StringOrEmpty() == state.tipText);
    const auto tips = data.Factory("hud_tip_text_factory");
    check(tips.size() == 1 && tips.front().id == "hud_tip_text" && tips.front().identity == "tip:3");
    state.tipVisible = false;
    check(data.Factory("hud_tip_text_factory").empty());
    check(data.Global("#tip_text", value) && value.StringOrEmpty() == state.tipText);
    std::cout << "HUD text background and text opacity checks passed\n";
}
