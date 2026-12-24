#include "client/systems/resources/ItemVisualDefinition.hpp"

#include <gtest/gtest.h>

using namespace perlin;
TEST(CustomItemVisual, GenericIconsAreForBlocksOnly) {
    EXPECT_TRUE(itemvisual::RetryGenericIcon("minecraft:grass_block", false));
    EXPECT_TRUE(itemvisual::RetryGenericIcon("minecraft:grass", false));
    EXPECT_FALSE(itemvisual::RetryGenericIcon("minecraft:missing", true));
    EXPECT_TRUE(itemvisual::RetryGenericIcon("server:custom_block", true));
}

TEST(CustomItemVisual, BlockAppearanceKey) {
    EXPECT_EQ(itemvisual::BlockAppearanceKey("minecraft:grass;0"), "minecraft:grass_block");
    EXPECT_EQ(itemvisual::BlockAppearanceKey("grass"), "minecraft:grass_block");
    EXPECT_EQ(itemvisual::BlockAppearanceKey("minecraft:short_grass"), "minecraft:short_grass");
    EXPECT_EQ(itemvisual::BlockAppearanceKey("server:grass#123"), "server:grass");
}

TEST(CustomItemVisual, IconKey) {
    const auto parse = [](std::string_view source) {
        json::Value value;
        std::string error;
        EXPECT_TRUE(json::Value::Parse(source, value, error));
        return value;
    };
    for (const auto* source : {R"("swim:throwing_tnt")", R"({"texture":"swim:throwing_tnt"})",
                               R"({"textures":{"default":"swim:throwing_tnt","dyed":"other"}})",
                               R"({"value":{"textures":{"default":{"path":"swim:throwing_tnt"}}}})"}) {
        const auto value = parse(source);
        EXPECT_EQ(itemvisual::IconKey(&value), "swim:throwing_tnt");
    }
}

TEST(CustomItemVisual, PositiveLimit) {
    const auto parse = [](std::string_view source) {
        json::Value value;
        std::string error;
        EXPECT_TRUE(json::Value::Parse(source, value, error));
        return value;
    };
    const auto properties = parse(R"({"max_stack_size":12,"max_durability":3000,"invalid":1.5})");
    EXPECT_EQ(itemvisual::PositiveLimit(&properties, "max_stack_size", 255), 12);
    EXPECT_EQ(itemvisual::PositiveLimit(&properties, "max_durability", 65535), 3000);
    EXPECT_FALSE(itemvisual::PositiveLimit(&properties, "max_durability", 255));
    EXPECT_FALSE(itemvisual::PositiveLimit(&properties, "invalid", 255));
    EXPECT_FALSE(itemvisual::PositiveLimit(nullptr, "missing", 255));
}

TEST(CustomItemVisual, BlockIcon) {
    const auto parse = [](std::string_view source) {
        json::Value value;
        std::string error;
        EXPECT_TRUE(json::Value::Parse(source, value, error));
        return value;
    };
    const auto empty = parse(R"({"textures":{"default":""}})");
    EXPECT_TRUE(itemvisual::IconKey(&empty).empty());
    const auto placer = parse(R"({"block":{"name":"tnt"}})");
    EXPECT_EQ(itemvisual::BlockIcon(&placer), "minecraft:tnt");
}

TEST(CustomItemVisual, IconCandidates) {
    const auto keys = itemvisual::IconCandidates("swimcore.pvp:throwing_tnt", "swim:custom_icon");
    EXPECT_EQ(keys.front(), "swim:custom_icon");
    EXPECT_NE(std::find(keys.begin(), keys.end(), "swimcore_pvp_throwing_tnt"), keys.end());
    EXPECT_EQ(keys.back(), "throwing_tnt");
    EXPECT_EQ(itemvisual::FallbackBlock("swimcore.pvp:throwing_tnt", ""), "minecraft:tnt");
    EXPECT_EQ(itemvisual::FallbackBlock("swimcore.pvp:throwing_tnt", "minecraft:stone"), "minecraft:stone");
    EXPECT_TRUE(itemvisual::FallbackBlock("example:unknown", "").empty());
}
