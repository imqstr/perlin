#include "client/ui/FormInteraction.hpp"

#include <gtest/gtest.h>

using namespace perlin::ui;

TEST(FormInteraction, ButtonsAnswerWithTheirIndex) {
    const std::vector<FormButton> rows{{"heading", "", "", "header"},
                                       {"play", "", "", "button"},
                                       {"separator", "", "", "divider"},
                                       {"settings", "", "", ""},
                                       {"info", "", "", "label"}};
    EXPECT_EQ(FormButtonResponse(rows, 1), 0);
    EXPECT_EQ(FormButtonResponse(rows, 3), 1);
    for (int i : {-1, 0, 2, 4, 5, 500})
        EXPECT_FALSE(FormButtonResponse(rows, i));
    for (auto s : {"", "-1", "abc", "1x", "0:1", " 2", "999999999999999999999"})
        EXPECT_FALSE(ParseFormIndex(s));
    EXPECT_EQ(ParseFormIndex("0"), 0);
    EXPECT_EQ(ParseFormIndex("42"), 42);
}

TEST(FormInteraction, ButtonMappings) {
    const auto mapping = [](const char* s) {
        perlin::json::Value v;
        std::string error;
        EXPECT_TRUE(perlin::json::Value::Parse(s, v, error));
        return PointerButtonMapping(v);
    };
    EXPECT_FALSE(mapping(
        R"({"from_button_id":"button.controller_select","to_button_id":"button.form_button_click","mapping_type":"global","input_mode_condition":"gamepad_and_not_gaze"})"));
    EXPECT_FALSE(mapping(R"({"from_button_id":"button.menu_select","ignored":true})"));
    EXPECT_FALSE(mapping(R"({"input_mode_condition":"gamepad"})"));
    EXPECT_TRUE(mapping(
        R"({"from_button_id":"button.menu_select","to_button_id":"button.form_button_click","mapping_type":"pressed"})"));
    EXPECT_TRUE(mapping(R"({"from_button_id":"button.menu_ok","input_mode_condition":"not_gamepad"})"));
    // Hotbar keys are shortcuts to their button. They do not make it a pointer target.
    EXPECT_FALSE(mapping(
        R"({"from_button_id":"button.slot1","to_button_id":"button.form_button_click","mapping_type":"global"})"));
    EXPECT_EQ(PackButtonEvent("jb:button.news_next:0"), "button.news_next");
    EXPECT_EQ(PackButtonEvent("jb:button.news_next"), "button.news_next");
    EXPECT_TRUE(PackButtonEvent("fb:0").empty());
    EXPECT_TRUE(PackButtonEvent("").empty());
}
