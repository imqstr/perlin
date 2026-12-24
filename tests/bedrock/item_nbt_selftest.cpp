#include "client/systems/multiplayer/ItemNbtInfo.hpp"

#include <gtest/gtest.h>
#include <algorithm>
#include <string_view>
#include <vector>

TEST(ItemNbt, ReadsALoadedCrossbow) {
    using perlin::ParseItemNbt;
    // Literal ItemStackBase::_setChargedItem/save layout: chargedItem is a
    // compound, Name a string, Count a byte, and projectile Damage a short.
    const std::vector<uint8_t> arrow{10,  0,   0,   10,  11,  0,   'c', 'h', 'a', 'r', 'g', 'e', 'd',
                                     'I', 't', 'e', 'm', 8,   4,   0,   'N', 'a', 'm', 'e', 15,  0,
                                     'm', 'i', 'n', 'e', 'c', 'r', 'a', 'f', 't', ':', 'a', 'r', 'r',
                                     'o', 'w', 1,   5,   0,   'C', 'o', 'u', 'n', 't', 1,   2,   6,
                                     0,   'D', 'a', 'm', 'a', 'g', 'e', 5,   0,   0,   0};
    const auto parsed = ParseItemNbt(arrow);
    EXPECT_TRUE(parsed.ok) << "saved charged projectile is decoded from direct Name and Count tags";
    EXPECT_EQ(parsed.chargedItemName, "minecraft:arrow");
    EXPECT_EQ(parsed.chargedItemCount, 1);
    EXPECT_TRUE(parsed.customName.empty())
        << "nested projectile name and damage do not become weapon metadata";
    EXPECT_FALSE(parsed.hasDamage);
    EXPECT_EQ(parsed.damage, -1);

    const std::vector<uint8_t> network{
        10,  0,   10,  11,  'c', 'h', 'a', 'r', 'g', 'e', 'd', 'I', 't', 'e', 'm', 8,   4,   'N', 'a',
        'm', 'e', 25,  'm', 'i', 'n', 'e', 'c', 'r', 'a', 'f', 't', ':', 'f', 'i', 'r', 'e', 'w', 'o',
        'r', 'k', '_', 'r', 'o', 'c', 'k', 'e', 't', 1,   5,   'C', 'o', 'u', 'n', 't', 1,   0,   0};
    const auto rocket = ParseItemNbt(network);
    EXPECT_TRUE(rocket.ok) << "network NBT fallback decodes a complete charged firework root";
    EXPECT_EQ(rocket.chargedItemName, "minecraft:firework_rocket");
    EXPECT_EQ(rocket.chargedItemCount, 1);
    using Projectile = perlin::CrossbowState::Projectile;
    EXPECT_EQ(parsed.Crossbow(true).projectile, Projectile::Arrow)
        << "the loaded crossbow appearance uses the resolved projectile type";
    EXPECT_EQ(rocket.Crossbow(true).projectile, Projectile::Rocket);
    EXPECT_EQ(rocket.Crossbow(false).projectile, Projectile::None);
}

TEST(ItemNbt, QuickChargeNeedsAnActiveEnchantment) {
    using perlin::ParseItemNbt;
    const auto enchanted = [](std::string_view key) {
        std::vector<uint8_t> bytes{10, 0, 0, 9, static_cast<uint8_t>(key.size()), 0};
        bytes.insert(bytes.end(), key.begin(), key.end());
        bytes.insert(bytes.end(),
                     {10, 1, 0, 0, 0, 2, 2, 0, 'i', 'd', 35, 0, 2, 3, 0, 'l', 'v', 'l', 3, 0, 0, 0});
        return ParseItemNbt(bytes);
    };
    EXPECT_EQ(enchanted("ench").Crossbow(false).quickCharge, 3)
        << "only active Quick Charge enchantments change crossbow animation timing";
    EXPECT_EQ(enchanted("StoredEnchantments").Crossbow(false).quickCharge, 0);
}

TEST(ItemNbt, KeepsWeaponAndProjectileApart) {
    using perlin::ParseItemNbt;
    // Literal ItemStackBase::_setChargedItem/save layout: chargedItem is a
    // compound, Name a string, Count a byte, and projectile Damage a short.
    const std::vector<uint8_t> arrow{10,  0,   0,   10,  11,  0,   'c', 'h', 'a', 'r', 'g', 'e', 'd',
                                     'I', 't', 'e', 'm', 8,   4,   0,   'N', 'a', 'm', 'e', 15,  0,
                                     'm', 'i', 'n', 'e', 'c', 'r', 'a', 'f', 't', ':', 'a', 'r', 'r',
                                     'o', 'w', 1,   5,   0,   'C', 'o', 'u', 'n', 't', 1,   2,   6,
                                     0,   'D', 'a', 'm', 'a', 'g', 'e', 5,   0,   0,   0};

    auto named = arrow;
    named.pop_back();
    const std::vector<uint8_t> rootFields{3,   6,   0,   'D', 'a', 'm', 'a', 'g', 'e', 17,  0, 0, 0,
                                          10,  7,   0,   'd', 'i', 's', 'p', 'l', 'a', 'y', 8, 4, 0,
                                          'N', 'a', 'm', 'e', 3,   0,   'b', 'o', 'w', 0,   0};
    named.insert(named.end(), rootFields.begin(), rootFields.end());
    const auto weapon = ParseItemNbt(named);
    EXPECT_TRUE(weapon.ok) << "root durability and display name remain distinct from charged item metadata";
    EXPECT_TRUE(weapon.hasDamage);
    EXPECT_EQ(weapon.damage, 17);
    EXPECT_EQ(weapon.customName, "bow");
    EXPECT_EQ(weapon.chargedItemName, "minecraft:arrow");
}

TEST(ItemNbt, ReadsLunge) {
    using perlin::ParseItemNbt;

    const std::vector<uint8_t> lunge{10, 0, 0,   9,   4,  0, 'e', 'n', 'c', 'h', 10,  1,   0, 0, 0, 2,
                                     2,  0, 'i', 'd', 41, 0, 2,   3,   0,   'l', 'v', 'l', 3, 0, 0, 0};
    const auto lungeInfo = ParseItemNbt(lunge);
    EXPECT_TRUE(lungeInfo.ok) << "lunge nbt parses";
    ASSERT_EQ(lungeInfo.activeEnchants.size(), 1) << "lunge nbt enchantment is present";
    ASSERT_FALSE(lungeInfo.activeEnchants.empty())
        << "bedrock lunge 3 enchantment id 41 is present as an active enchantment";
    EXPECT_EQ(lungeInfo.activeEnchants.front(), (std::pair<int, int>{41, 3}));
}

TEST(ItemNbt, CountDecidesIfItIsLoaded) {
    using perlin::ParseItemNbt;
    // Literal ItemStackBase::_setChargedItem/save layout: chargedItem is a
    // compound, Name a string, Count a byte, and projectile Damage a short.
    const std::vector<uint8_t> arrow{10,  0,   0,   10,  11,  0,   'c', 'h', 'a', 'r', 'g', 'e', 'd',
                                     'I', 't', 'e', 'm', 8,   4,   0,   'N', 'a', 'm', 'e', 15,  0,
                                     'm', 'i', 'n', 'e', 'c', 'r', 'a', 'f', 't', ':', 'a', 'r', 'r',
                                     'o', 'w', 1,   5,   0,   'C', 'o', 'u', 'n', 't', 1,   2,   6,
                                     0,   'D', 'a', 'm', 'a', 'g', 'e', 5,   0,   0,   0};

    constexpr std::string_view countTag = "Count";
    const auto countName = std::search(arrow.begin(), arrow.end(), countTag.begin(), countTag.end());
    EXPECT_NE(countName, arrow.end()) << "literal charged fixture has its Count tag";
    if (countName != arrow.end()) {
        const size_t offset = static_cast<size_t>(countName - arrow.begin());
        auto empty = arrow;
        empty[offset + 5] = 0;
        EXPECT_TRUE(ParseItemNbt(empty).ok) << "zero count remains an empty charged stack";
        EXPECT_EQ(ParseItemNbt(empty).chargedItemCount, 0);
        auto missing = arrow;
        missing.erase(missing.begin() + offset - 3, missing.begin() + offset + 6);
        EXPECT_TRUE(ParseItemNbt(missing).ok) << "a name alone does not imply a loaded projectile";
        EXPECT_EQ(ParseItemNbt(missing).chargedItemCount, 0);
        auto wrongType = arrow;
        wrongType[offset - 3] = 2;
        wrongType.insert(wrongType.begin() + offset + 6, 0);
        EXPECT_TRUE(ParseItemNbt(wrongType).ok)
            << "a non-byte Count is not treated as saved projectile count";
        EXPECT_EQ(ParseItemNbt(wrongType).chargedItemCount, 0);
    }
}

TEST(ItemNbt, IgnoresNestedChargedItems) {
    using perlin::ParseItemNbt;
    // Literal ItemStackBase::_setChargedItem/save layout: chargedItem is a
    // compound, Name a string, Count a byte, and projectile Damage a short.
    const std::vector<uint8_t> arrow{10,  0,   0,   10,  11,  0,   'c', 'h', 'a', 'r', 'g', 'e', 'd',
                                     'I', 't', 'e', 'm', 8,   4,   0,   'N', 'a', 'm', 'e', 15,  0,
                                     'm', 'i', 'n', 'e', 'c', 'r', 'a', 'f', 't', ':', 'a', 'r', 'r',
                                     'o', 'w', 1,   5,   0,   'C', 'o', 'u', 'n', 't', 1,   2,   6,
                                     0,   'D', 'a', 'm', 'a', 'g', 'e', 5,   0,   0,   0};
    auto nested = arrow;
    nested.insert(nested.begin() + 3, {10, 5, 0, 'o', 't', 'h', 'e', 'r'});
    nested.push_back(0);
    EXPECT_TRUE(ParseItemNbt(nested).ok)
        << "a chargedItem inside an unrelated nested compound is not weapon charge state";
    EXPECT_TRUE(ParseItemNbt(nested).chargedItemName.empty());
}

TEST(ItemNbt, ListsTheStacksOfAShulkerBox) {
    std::vector<uint8_t> box{10, 0, 0};
    const auto tag = [&](uint8_t type, std::string_view key) {
        box.insert(box.end(), {type, static_cast<uint8_t>(key.size()), 0});
        box.insert(box.end(), key.begin(), key.end());
    };
    const auto text = [&](std::string_view value) {
        box.insert(box.end(), {static_cast<uint8_t>(value.size()), 0});
        box.insert(box.end(), value.begin(), value.end());
    };
    tag(9, "Items");
    box.insert(box.end(), {10, 2, 0, 0, 0});
    tag(8, "Name");
    text("minecraft:diamond");
    tag(1, "Count");
    box.push_back(64);
    tag(2, "Damage");
    box.insert(box.end(), {3, 0});
    tag(1, "Slot");
    box.insert(box.end(), {7, 0});
    tag(1, "Count");
    box.push_back(1);
    tag(10, "tag");
    tag(10, "display");
    tag(8, "Name");
    text("Kept");
    box.insert(box.end(), {0, 0});
    tag(8, "Name");
    text("minecraft:stick");
    box.insert(box.end(), {0, 0});
    const auto stored = perlin::ParseItemNbt(box);
    EXPECT_TRUE(stored.ok);
    EXPECT_TRUE(stored.customName.empty());
    EXPECT_FALSE(stored.hasDamage);
    ASSERT_EQ(stored.contents.size(), 2);
    EXPECT_TRUE((stored.contents[0] == perlin::StoredItem{"minecraft:diamond", 3, 64, {}}));
    EXPECT_TRUE((stored.contents[1] == perlin::StoredItem{"minecraft:stick", 0, 1, "Kept"}));
}

TEST(ItemNbt, RejectsTruncatedAndTrailingData) {
    using perlin::ParseItemNbt;
    // Literal ItemStackBase::_setChargedItem/save layout: chargedItem is a
    // compound, Name a string, Count a byte, and projectile Damage a short.
    const std::vector<uint8_t> arrow{10,  0,   0,   10,  11,  0,   'c', 'h', 'a', 'r', 'g', 'e', 'd',
                                     'I', 't', 'e', 'm', 8,   4,   0,   'N', 'a', 'm', 'e', 15,  0,
                                     'm', 'i', 'n', 'e', 'c', 'r', 'a', 'f', 't', ':', 'a', 'r', 'r',
                                     'o', 'w', 1,   5,   0,   'C', 'o', 'u', 'n', 't', 1,   2,   6,
                                     0,   'D', 'a', 'm', 'a', 'g', 'e', 5,   0,   0,   0};
    for (size_t length = 0; length < arrow.size(); ++length) {
        const std::vector<uint8_t> truncated(arrow.begin(), arrow.begin() + length);
        const auto value = ParseItemNbt(truncated);
        // The three-byte prefix is itself a complete empty network-NBT root.
        // Every other truncation must fail both representations.
        EXPECT_TRUE(length == 3 || !value.ok)
            << "truncated item data cannot expose a partially decoded loaded projectile";
        EXPECT_TRUE(value.chargedItemName.empty());
        EXPECT_EQ(value.chargedItemCount, 0);
    }
    auto trailing = arrow;
    trailing.push_back(1);
    EXPECT_FALSE(ParseItemNbt(trailing).ok) << "the metadata parser consumes exactly one complete NBT root";
}
