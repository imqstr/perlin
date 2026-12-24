#include "client/systems/multiplayer/ItemCooldowns.hpp"

#include <gtest/gtest.h>
#include <limits>

using namespace perlin;

TEST(ItemCooldown, CountsDownPerCategory) {
    using itemcooldown::State;
    using itemcooldown::Type;
    State state;
    EXPECT_FALSE(state.Active("ender_pearl"));
    state.Start("ender_pearl", 3);
    EXPECT_EQ(state.Remaining("minecraft:ender_pearl"), 3);
    EXPECT_EQ(state.Progress("ender_pearl"), 1.0f);
    EXPECT_TRUE(state.Active("ender_pearl"));
    EXPECT_FALSE(state.Active("example:ender_pearl"));
    state.Tick();
    EXPECT_EQ(state.Remaining("minecraft:ender_pearl"), 2);
    EXPECT_GT(state.Progress("ender_pearl"), 0.66f);
    EXPECT_LT(state.Progress("ender_pearl"), 0.67f);
    state.Start("minecraft:ender_pearl", 1);
    EXPECT_EQ(state.Remaining("ender_pearl"), 1);
    EXPECT_EQ(state.Progress("ender_pearl"), 1.0f);
    state.Tick();
    EXPECT_EQ(state.Remaining("ender_pearl"), 0);
    EXPECT_FALSE(state.Active("ender_pearl"));
    EXPECT_EQ(state.Progress("ender_pearl"), 0.0f);
    state.Tick();
    EXPECT_EQ(state.Remaining("ender_pearl"), 0);

    state.Start("example:group", 20);
    state.Start("example:group", 2);
    state.Start("example:other", 7);
    state.Tick();
    EXPECT_EQ(state.Remaining("example:group"), 1);
    EXPECT_EQ(state.Remaining("example:other"), 6);
    EXPECT_EQ(state.Remaining("group"), 0);
    state.Start("example:group", 0);
    EXPECT_FALSE(state.Active("example:group"));

    for (int32_t duration : {-1, std::numeric_limits<int32_t>::min()}) {
        state.Start("negative", duration);
        EXPECT_FALSE(state.Active("negative"));
        state.Tick();
        EXPECT_EQ(state.Remaining("negative"), duration);
    }
    state.Start("maximum", std::numeric_limits<int32_t>::max());
    state.Tick();
    EXPECT_EQ(state.Remaining("maximum"), std::numeric_limits<int32_t>::max() - 1);
    state.Start("", 2);
    EXPECT_EQ(state.Remaining("minecraft:"), 2);
    state.Clear();
    EXPECT_EQ(state.Remaining("example:other"), 0);
    EXPECT_EQ(state.Remaining("maximum"), 0);
    EXPECT_EQ(state.Remaining("negative"), 0);
}

TEST(ItemCooldown, BuiltinDefinitions) {
    using itemcooldown::State;
    using itemcooldown::Type;

    for (const char* name : {"ender_pearl", "goat_horn", "ice_bomb", "shield"}) {
        const auto definition = itemcooldown::BuiltinDefinition(std::string("minecraft:") + name);
        ASSERT_TRUE(definition);
        EXPECT_EQ(definition->category, name);
        EXPECT_EQ(definition->type, Type::Use);
    }
    EXPECT_FALSE(itemcooldown::BuiltinDefinition("example:ender_pearl"));
    EXPECT_FALSE(itemcooldown::BuiltinDefinition("minecraft:stone"));
    const auto pearl = itemcooldown::BuiltinDefinition("minecraft:ender_pearl");
    ASSERT_TRUE(pearl);
    EXPECT_EQ(pearl->durationTicks, 20);
}

TEST(ItemCooldown, ComponentDefinitions) {
    using itemcooldown::State;
    using itemcooldown::Type;

    json::Value component = json::Value::MakeObject();
    EXPECT_FALSE(itemcooldown::ComponentDefinition(nullptr));
    EXPECT_FALSE(itemcooldown::ComponentDefinition(&component));
    component.Set("category", json::Value("example:shared"));
    auto definition = itemcooldown::ComponentDefinition(&component);
    ASSERT_TRUE(definition);
    EXPECT_EQ(definition->category, "example:shared");
    EXPECT_EQ(definition->type, Type::Use);
    component.Set("type", json::Value("attack"));
    definition = itemcooldown::ComponentDefinition(&component);
    ASSERT_TRUE(definition);
    EXPECT_EQ(definition->type, Type::Attack);
    component.Set("type", json::Value("use"));
    definition = itemcooldown::ComponentDefinition(&component);
    ASSERT_TRUE(definition);
    EXPECT_EQ(definition->type, Type::Use);
    component.Set("duration", json::Value(0.5));
    definition = itemcooldown::ComponentDefinition(&component);
    ASSERT_TRUE(definition);
    EXPECT_EQ(definition->durationTicks, 10);
    component.Set("duration", json::Value(0.129));
    definition = itemcooldown::ComponentDefinition(&component);
    ASSERT_TRUE(definition);
    EXPECT_EQ(definition->durationTicks, 2);
    component.Set("duration", json::Value(-0.129));
    definition = itemcooldown::ComponentDefinition(&component);
    ASSERT_TRUE(definition);
    EXPECT_EQ(definition->durationTicks, -2);
    component.Set("duration", json::Value(std::numeric_limits<double>::infinity()));
    definition = itemcooldown::ComponentDefinition(&component);
    ASSERT_TRUE(definition);
    EXPECT_EQ(definition->durationTicks, 0);
    component.Set("type", json::Value("invalid"));
    EXPECT_FALSE(itemcooldown::ComponentDefinition(&component));
    component.Set("type", json::Value(1));
    EXPECT_FALSE(itemcooldown::ComponentDefinition(&component));
    component.Set("type", json::Value("use"));
    component.Set("category", json::Value(1));
    EXPECT_FALSE(itemcooldown::ComponentDefinition(&component));
}
