#include "client/systems/multiplayer/ItemCooldowns.hpp"
#include "client/systems/multiplayer/NbtJson.hpp"
#include "network/java/JavaChat.hpp"
#include "network/java/JavaForgeStatus.hpp"
#include "network/java/JavaTextures.hpp"

#include <gmock/gmock.h>
#include <gtest/gtest.h>

TEST(JsonuiValueIntegration, ServesEveryReader) {
    using namespace perlin;
    json::Value value;
    std::string error;
    const auto parse = [&](std::string_view text) {
        const bool ok = json::Value::Parse(text, value, error);
        EXPECT_TRUE(ok) << "JSON parses with shared variant Value";
        return ok;
    };
    if (parse(
            R"({"text":"page","color":"red","bold":true,"clickEvent":{"action":"change_page","value":2}})")) {
        const auto style = java::Style(value, {});
        EXPECT_EQ(style.color, 'c') << "chat style reads strings and bools";
        EXPECT_TRUE(style.bold);
        EXPECT_EQ(java::ClickAction(value, {}), std::string("java:page:2")) << "integer page action";
    }
    const auto chat = java::ReadRichChat(
        R"([{"text":"one"},{"text":"two","clickEvent":{"action":"open_url","value":"https://example.org"}}])");
    EXPECT_THAT(chat.text, testing::HasSubstr("one")) << "chat arrays preserve clickable text";
    EXPECT_THAT(chat.text, testing::HasSubstr("two"));
    ASSERT_EQ(chat.actions.size(), 1);
    EXPECT_EQ(chat.actions[0].command, "url:https://example.org");
    if (parse(R"({"modinfo":{"type":"FML","modList":[{"modid":"test","version":"1"},{"modid":3}]}})")) {
        const auto forge = java::v1122::ReadForgeStatus(value);
        ASSERT_TRUE(forge) << "Forge status array";
        ASSERT_EQ(forge->mods.size(), 1);
        EXPECT_EQ(forge->mods[0].first, "test");
    }
    if (parse(
            R"({"profile":{"properties":[{"name":"textures","value":"eyJ0ZXh0dXJlcyI6eyJTS0lOIjp7InVybCI6Imh0dHBzOi8vdGV4dHVyZXMubWluZWNyYWZ0Lm5ldC90ZXh0dXJlL2FiY2RlZjAxMjM0NTY3ODlhYmNkZWYwMTIzNDU2Nzg5YWJjZGVmMDEyMzQ1Njc4OWFiY2RlZjAxMjM0NTY3ODkifX19"}]}})")) {
        EXPECT_FALSE(java::HeadProfileTexture(value).empty())
            << "profile texture resolves through array accessors";
    }
    if (parse(R"({"category":"shield","type":"attack","duration":2})")) {
        const auto def = itemcooldown::ComponentDefinition(&value);
        ASSERT_TRUE(def) << "cooldown string and integer fields";
        EXPECT_EQ(def->type, itemcooldown::Type::Attack);
        EXPECT_EQ(def->durationTicks, 40);
    }
    // Network NBT: compound with three named byte tags and an end marker.
    const std::vector<uint8_t> nbt{10, 0, 1, 1, 'a', 0, 1, 1, 'b', 1, 1, 1, 'c', 7, 0};
    const bool decoded = NetworkNbtToJson(nbt, value);
    const auto* a = value.Find("a");
    const auto* b = value.Find("b");
    const auto* c = value.Find("c");
    EXPECT_TRUE(decoded) << "NBT boolean and non-boolean bytes have valid variant representations";
    ASSERT_TRUE(a);
    EXPECT_TRUE(a->IsBool());
    EXPECT_FALSE(a->BoolOr());
    ASSERT_TRUE(b);
    EXPECT_TRUE(b->BoolOr());
    ASSERT_TRUE(c);
    EXPECT_TRUE(c->IsNumber());
    EXPECT_EQ(c->NumberOr(), 7);
}
