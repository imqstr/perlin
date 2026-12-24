#include "client/systems/actor/EntityVisibility.hpp"
#include <gtest/gtest.h>
#include <limits>
using namespace perlin::entity;

TEST(EntityVisibility, HiddenModels) {
    constexpr uint64_t invisible = 1ull << 5, canShow = 1ull << 14;
    const auto nan = std::numeric_limits<float>::quiet_NaN();
    EXPECT_FALSE(HiddenByMetadata(0, 1));
    EXPECT_TRUE(HiddenByMetadata(invisible, 1));
    EXPECT_TRUE(HiddenByMetadata(canShow | invisible, 1));
    EXPECT_TRUE(HiddenByMetadata(0, 0));
    EXPECT_TRUE(HiddenByMetadata(0, -1));
    EXPECT_TRUE(HiddenByMetadata(0, nan));
}

TEST(EntityVisibility, HiddenEquipment) {
    constexpr uint64_t invisible = 1ull << 5;
    const auto nan = std::numeric_limits<float>::quiet_NaN();
    EXPECT_TRUE(RenderHiddenEquipment(invisible, 1, true, false));
    EXPECT_FALSE(RenderHiddenEquipment(invisible, 1, false, false));
    EXPECT_FALSE(RenderHiddenEquipment(invisible, 0, true, false));
    EXPECT_FALSE(RenderHiddenEquipment(invisible, -1, true, false));
    EXPECT_FALSE(RenderHiddenEquipment(invisible, nan, true, false));
    EXPECT_FALSE(RenderHiddenEquipment(invisible, 1, true, true));
    EXPECT_FALSE(RenderHiddenEquipment(0, 1, true, false));
}

TEST(EntityVisibility, ShownNameTags) {
    constexpr uint64_t invisible = 1ull << 5, canShow = 1ull << 14, alwaysShow = 1ull << 15;
    constexpr uint64_t unrelated = 1ull << 48;
    const auto nan = std::numeric_limits<float>::quiet_NaN();
    EXPECT_FALSE(NameAllowedByMetadata(invisible, 1, true));
    // Ordinary players and named NPCs must not require optional flag bits.
    for (bool player : {false, true}) {
        EXPECT_TRUE(NameAllowedByMetadata(0, 1, player));
        EXPECT_TRUE(NameAllowedByMetadata(unrelated, 1, player));
        EXPECT_TRUE(NameAllowedByMetadata(canShow, 1, player));
        EXPECT_TRUE(NameAllowedByMetadata(alwaysShow, 1, player));
        EXPECT_TRUE(NameAllowedByMetadata(0, 1, player, false));
        EXPECT_FALSE(NameAllowedByMetadata(invisible, 1, player));
        EXPECT_FALSE(NameAllowedByMetadata(invisible | canShow, 1, player));
        EXPECT_FALSE(NameAllowedByMetadata(0, 0, player));
        EXPECT_FALSE(NameAllowedByMetadata(alwaysShow, -1, player));
        EXPECT_FALSE(NameAllowedByMetadata(alwaysShow, nan, player));
    }
}

TEST(EntityVisibility, HiddenModelsCanKeepTheirNameTag) {
    constexpr uint64_t invisible = 1ull << 5, alwaysShow = 1ull << 15;
    // A hidden model and a hidden nametag are different states.
    EXPECT_TRUE(NameAllowedByMetadata(invisible | alwaysShow, 1, false));
    EXPECT_TRUE(NameAllowedByMetadata(invisible, 1, false, true));
    EXPECT_FALSE(NameAllowedByMetadata(invisible | alwaysShow, 1, false, false));
    EXPECT_FALSE(NameAllowedByMetadata(invisible | alwaysShow, 1, true));
    EXPECT_FALSE(NameAllowedByMetadata(invisible, 1, true, true));
    EXPECT_TRUE(NameAllowedByMetadata(alwaysShow, 0, false));
    EXPECT_TRUE(NameAllowedByMetadata(0, 0, false, true));
    EXPECT_TRUE(HiddenByMetadata(invisible | alwaysShow, 1));
    EXPECT_TRUE(HiddenByMetadata(alwaysShow, 0));
}

TEST(EntityVisibility, DecodesTheAlwaysShowFlag) {
    EXPECT_EQ(DecodeAlwaysShowName(0), false);
    EXPECT_EQ(DecodeAlwaysShowName(1), true);
    EXPECT_EQ(DecodeAlwaysShowName(-2), true);
    EXPECT_FALSE(DecodeAlwaysShowName(-1).has_value());
    EXPECT_FALSE(DecodeAlwaysShowName(255).has_value());
    EXPECT_FALSE(DecodeAlwaysShowName(256).has_value());
}

TEST(EntityVisibility, NameTagText) {
    EXPECT_FALSE(AcceptNameTagUpdate("", true));
    EXPECT_TRUE(AcceptNameTagUpdate("", false));
    EXPECT_TRUE(AcceptNameTagUpdate("NPC", true));
    EXPECT_EQ(NameTagText(true, false, "", "Player"), "Player");
    EXPECT_TRUE(NameTagText(true, true, "", "Player").empty());
    EXPECT_EQ(NameTagText(true, true, "Custom", "Player"), "Custom");
    EXPECT_EQ(NameTagText(false, false, "NPC", ""), "NPC");
    EXPECT_TRUE(NameTagText(false, false, "", "Zombie").empty());
}
