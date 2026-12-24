#include "client/systems/multiplayer/DduiState.hpp"
#include <gtest/gtest.h>
#include <limits>
using namespace perlin;
using namespace perlin::ui;

TEST(DduiState, ChangesAreCountedPerPath) {
    DduiScreen screen{"minecraft:custom_form", 7, 42};
    EXPECT_EQ(screen.StoreName(), "custom_form_data_42");
    DduiState state;
    json::Value form;
    std::string error;
    EXPECT_TRUE(json::Value::Parse(
        R"({"layout":{"0":{"toggled":false,"value":3}},"title":"Test","layout[1]":{"text":"a"}})", form,
        error));
    const auto name = screen.StoreName();
    EXPECT_TRUE(state.Change(name, "modalForm", 4, form));
    EXPECT_TRUE(state.Change(name, "other", 0, json::Value(true)));
    EXPECT_FALSE(state.Change(name, "modalForm", 3, form));
    EXPECT_TRUE(state.Update(name, "modalForm", "layout[0].toggled", {4, 1}, json::Value(true)));
    EXPECT_FALSE(state.Update(name, "modalForm", "layout[0].toggled", {4, 1}, json::Value(false)));
    EXPECT_FALSE(state.Update(name, "modalForm", "layout[0].toggled", {3, 99}, json::Value(false)));
    EXPECT_FALSE(state.Update(name, "modalForm", "layout[0].toggled", {4, 2}, json::Value("bad")));
    EXPECT_FALSE(state.Update(name, "modalForm", "layout[0].unknown", {4, 1}, json::Value(true)));
    EXPECT_TRUE(state.Update(name, "modalForm", "layout[1].text", {4, 1}, json::Value("b")));
    EXPECT_EQ(DduiState::At(*state.Read(name, "modalForm"), "layout[1].text")->StringOrEmpty(), "b");
    EXPECT_TRUE(DduiState::At(*state.Read(name, "modalForm"), "layout[0].toggled")->BoolOr());
    auto next = state.Next(name, "modalForm", "layout[0].toggled");
    ASSERT_TRUE(next);
    EXPECT_EQ(next->property, 4);
    EXPECT_EQ(next->path, 2);
    EXPECT_TRUE(state.Change(name, "modalForm", 5, form));
    next = state.Next(name, "modalForm", "layout[0].toggled");
    ASSERT_TRUE(next);
    EXPECT_EQ(next->property, 5);
    EXPECT_EQ(next->path, 1);
    EXPECT_TRUE(state.Remove(name, ""));
    EXPECT_FALSE(state.Read(name, "modalForm"));
    EXPECT_FALSE(state.Read(name, "other"));
}

TEST(DduiState, ReadsOptions) {
    std::string error;
    json::Value options;
    EXPECT_TRUE(json::Value::Parse(R"([{"label":"One","value":42},{"label":{"text":"Two"},"value":-7}])",
                                   options, error));
    auto parsed = ReadDduiOptions(options);
    ASSERT_EQ(parsed.size(), 2);
    EXPECT_EQ(parsed[0].label.StringOrEmpty(), "One");
    EXPECT_EQ(parsed[0].value, 42);
    EXPECT_EQ(parsed[1].label.Find("text")->StringOrEmpty(), "Two");
    EXPECT_EQ(parsed[1].value, -7);
    EXPECT_EQ(DduiOptionIndex({42, -7}, -7), 1);
    EXPECT_EQ(DduiOptionIndex({42, -7}, 0), -1);
}

TEST(DduiState, ReplacesWholeForms) {
    DduiScreen screen{"minecraft:custom_form", 7, 42};
    DduiState state;
    std::string error;
    const auto name = screen.StoreName();
    json::Value literals;
    EXPECT_TRUE(json::Value::Parse(R"({"a":{"b":{"c":1}},"a.b":{"c":2},"a.b.c":{"d":3}})", literals, error));
    EXPECT_EQ(DduiState::At(literals, "a.b.c.d")->NumberOr(), 3);
    const auto toggle = DduiState::VariableName(name, "layout[0].toggled");
    const auto number = DduiState::VariableName(name, "layout[0].value");
    const auto text = DduiState::VariableName(name, "title");
    EXPECT_TRUE(state.SetVariable(toggle, 4, json::Value(false)));
    EXPECT_TRUE(state.SetVariable(number, 9, json::Value(3)));
    EXPECT_TRUE(state.SetVariable(text, 12, json::Value("Hello")));
    EXPECT_EQ(state.NextVariable(name, "layout[0].toggled", json::Value(true)), 5u);
    EXPECT_EQ(state.NextVariable(name, "layout.0.toggled", json::Value(true)), 5u);
    EXPECT_EQ(state.NextVariable(name, "layout[0].value", json::Value(4.5)), 10u);
    EXPECT_EQ(state.NextVariable(name, "title", json::Value("World")), 13u);
    EXPECT_FALSE(state.NextVariable(name, "layout[0].toggled", json::Value(1)));
    EXPECT_FALSE(state.NextVariable(name, "layout[0].value", json::Value("4")));
    EXPECT_FALSE(
        state.NextVariable(name, "layout[0].value", json::Value(std::numeric_limits<double>::infinity())));
    EXPECT_FALSE(state.NextVariable(name, "title", json::Value::MakeObject()));
    EXPECT_FALSE(state.NextVariable(name, "missing", json::Value(true)));
    EXPECT_FALSE(state.NextVariable("missing", "title", json::Value("World")));
    EXPECT_TRUE(state.SetVariable(toggle, 5, json::Value(true)));
    EXPECT_EQ(state.NextVariable(name, "layout[0].toggled", json::Value(false)), 6u);
}
