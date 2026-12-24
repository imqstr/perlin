#include "client/systems/multiplayer/ItemDamage.hpp"
#include "client/systems/multiplayer/ItemNbtInfo.hpp"
#include "network/bedrock/PacketDispatcher.hpp"
#include "protocol/Packets.hpp"

#include <gtest/gtest.h>
#include <limits>

namespace {

    const std::vector<uint8_t> kDamage7{10, 0, 0, 3, 6, 0, 'D', 'a', 'm', 'a', 'g', 'e', 7, 0, 0, 0, 0};
    const std::vector<uint8_t> kDamageMinus2{10,  0,   0,   3,   6,   0,   'D', 'a', 'm',
                                             'a', 'g', 'e', 254, 255, 255, 255, 0};

    template <class Extra> void CheckExtraPreservation(Extra extra, const char* message) {
        using namespace perlin;
        extra.canPlaceOn = {"minecraft:stone", "custom:block"};
        extra.canDestroy = {"minecraft:oak_log"};
        extra.nbt.emplace();
        extra.nbt->version = 1;
        extra.nbt->nbt.bytes = kDamage7;
        extra.hasNbt = decltype(extra.hasNbt)::True;
        if constexpr (requires { extra.blockingTick; })
            extra.blockingTick = -123456789;
        proto::ItemV4 item;
        item.networkId = 12;
        item.count = 1;
        item.metadata = 99;
        item.hasStackId = true;
        item.stackId = 8102;
        item.blockRuntimeId = 321;
        item.extra = extra;
        EXPECT_TRUE(SetItemDamage(item, -2)) << message;
        const auto* after = std::get_if<Extra>(&item.extra);
        EXPECT_EQ(item.networkId, 12)
            << "damage update preserves item identity, count, auxiliary data, and stack network ID";
        EXPECT_EQ(item.count, 1);
        EXPECT_EQ(item.metadata, 99);
        EXPECT_TRUE(item.hasStackId);
        EXPECT_EQ(item.stackId, 8102);
        EXPECT_EQ(item.blockRuntimeId, 321);
        ASSERT_TRUE(after) << "damage update preserves extra-data restrictions and NBT version";
        EXPECT_EQ(after->canPlaceOn, extra.canPlaceOn);
        EXPECT_EQ(after->canDestroy, extra.canDestroy);
        EXPECT_TRUE(after->nbt);
        EXPECT_EQ(after->nbt->version, 1);
        EXPECT_EQ(after->nbt->nbt.bytes, kDamageMinus2);
        if constexpr (requires { extra.blockingTick; }) {
            ASSERT_TRUE(after) << "shield blocking tick is preserved";
            EXPECT_EQ(after->blockingTick, extra.blockingTick);
        }
    }
}

TEST(ArmorDamage, HurtArmorPacket) {
    using namespace perlin;
    // Matched 1.26.51 writes signed varints for cause/damage and an
    // unsigned varlong for the slot mask. Current official metadata agrees.
    const std::vector<uint8_t> wire{2, 24, 31};
    proto::HurtArmorPacket packet;
    packet.cause = 1;
    packet.damage = 12;
    packet.armorSlots = 31;
    EXPECT_EQ(net::Encode(packet), wire) << "HurtArmor slot mask uses unsigned varlong encoding";
    for (int version : {2193, 2225}) {
        net::context::SetProtocol(version);
        net::PacketDispatcher dispatcher;
        bool received = false;
        dispatcher.On<proto::HurtArmorPacket>([&](const proto::HurtArmorPacket& value) {
            received = value.cause == 1 && value.damage == 12 && value.armorSlots == 31;
        });
        dispatcher.Dispatch(proto::HurtArmorPacket::kId, wire.data(), wire.size());
        EXPECT_TRUE(received) << "matched and current protocol decode the literal HurtArmor mask fixture";
    }
    net::context::SetProtocol(0);
}

TEST(ArmorDamage, PlayerArmorDamagePacket) {
    using namespace perlin;
    const std::vector<uint8_t> wire{2, 2, 44, 1, 6, 254, 255};
    proto::PlayerArmorDamagePacket packet;
    packet.entries = {{proto::ArmorDamageEntryArmorSlot::Chestplate, 300},
                      {proto::ArmorDamageEntryArmorSlot::Boots, -2}};
    EXPECT_EQ(net::Encode(packet), wire)
        << "armor update encodes signed varint slots followed by little-endian signed shorts";
    for (int version : {2193, 2225}) {
        net::context::SetProtocol(version);
        net::PacketDispatcher dispatcher;
        bool received = false;
        dispatcher.On<proto::PlayerArmorDamagePacket>([&](const proto::PlayerArmorDamagePacket& value) {
            received = value.entries.size() == 2 &&
                       value.entries[0].armorSlot == proto::ArmorDamageEntryArmorSlot::Chestplate &&
                       value.entries[0].damage == 300 &&
                       value.entries[1].armorSlot == proto::ArmorDamageEntryArmorSlot::Boots &&
                       value.entries[1].damage == -2;
        });
        dispatcher.Dispatch(proto::PlayerArmorDamagePacket::kId, wire.data(), wire.size());
        EXPECT_TRUE(received) << "matched and current protocol decode the literal multi-slot damage fixture";
    }
    net::context::SetProtocol(0);
}

TEST(ArmorDamage, WritesTheDamageTag) {
    using namespace perlin;
    std::vector<uint8_t> bytes;
    EXPECT_TRUE(SetItemNbtDamage(bytes, 7))
        << "missing NBT creates a little-endian root compound with an int Damage tag";
    EXPECT_EQ(bytes, kDamage7);
    EXPECT_TRUE(SetItemNbtDamage(bytes, -2))
        << "signed 16-bit server damage is sign-extended into the int tag";
    EXPECT_EQ(bytes, kDamageMinus2);
    EXPECT_TRUE(ParseItemNbt(bytes).hasDamage) << "negative Damage is distinguishable from an absent tag";
    EXPECT_EQ(ParseItemNbt(bytes).damage, -2);
    EXPECT_TRUE(SetItemNbtDamage(bytes, -2)) << "authoritative damage replacement is idempotent";
    EXPECT_EQ(bytes, kDamageMinus2);
    EXPECT_TRUE(SetItemNbtDamage(bytes, std::numeric_limits<int16_t>::min()))
        << "minimum signed damage is retained without clamping";
    EXPECT_EQ(ParseItemNbt(bytes).damage, std::numeric_limits<int16_t>::min());
    EXPECT_TRUE(SetItemNbtDamage(bytes, std::numeric_limits<int16_t>::max()))
        << "maximum signed damage is retained without breaking the item";
    EXPECT_EQ(ParseItemNbt(bytes).damage, std::numeric_limits<int16_t>::max());
}

TEST(ArmorDamage, KeepsOtherTags) {
    using namespace perlin;
    // Nested Damage and an opaque byte array must not be rewritten.
    std::vector<uint8_t> bytes{10,  4,   0,   'r', 'o', 'o', 't', 10,  3,   0, 't', 'a', 'g', 3,
                               6,   0,   'D', 'a', 'm', 'a', 'g', 'e', 123, 0, 0,   0,   0,   2,
                               6,   0,   'D', 'a', 'm', 'a', 'g', 'e', 9,   0, 7,   4,   0,   'd',
                               'a', 't', 'a', 4,   0,   0,   0,   0,   255, 3, 10,  8,   4,   0,
                               'N', 'a', 'm', 'e', 3,   0,   'b', 'o', 'w', 0};
    const std::vector<uint8_t> expected{10, 4,   0,   'r', 'o', 'o', 't', 10,  3,   0,   't', 'a', 'g', 3,
                                        6,  0,   'D', 'a', 'm', 'a', 'g', 'e', 123, 0,   0,   0,   0,   3,
                                        6,  0,   'D', 'a', 'm', 'a', 'g', 'e', 7,   0,   0,   0,   7,   4,
                                        0,  'd', 'a', 't', 'a', 4,   0,   0,   0,   0,   255, 3,   10,  8,
                                        4,  0,   'N', 'a', 'm', 'e', 3,   0,   'b', 'o', 'w', 0};
    EXPECT_TRUE(SetItemNbtDamage(bytes, 7))
        << "only root Damage changes; unknown tags, nested tags, root name, and tag order survive";
    EXPECT_EQ(bytes, expected);
}

TEST(ArmorDamage, ReplacesOldDamageTags) {
    using namespace perlin;
    std::vector<uint8_t> bytes{10,  0, 0, 8, 6,   0,   'D', 'a', 'm', 'a', 'g', 'e', 1, 0,
                               'x', 2, 6, 0, 'D', 'a', 'm', 'a', 'g', 'e', 2,   0,   0};
    EXPECT_TRUE(SetItemNbtDamage(bytes, 7))
        << "Damage is replaced with one int tag even if its old type or duplicate tags differ";
    EXPECT_EQ(bytes, kDamage7);
}

TEST(ArmorDamage, RejectsBrokenNbt) {
    using namespace perlin;
    const std::vector<std::vector<uint8_t>> malformed{
        {3, 0, 0, 0, 0, 0, 0},
        {10, 0, 0},
        {10, 0, 0, 0, 42},
        {10, 0, 0, 3, 6, 0, 'D', 'a', 'm', 'a', 'g', 'e', 7, 0},
        {10, 0, 0, 7, 0, 0, 255, 255, 255, 255, 0},
        {10, 0, 0, 13, 0, 0, 0},
    };
    for (const auto& source : malformed) {
        auto bytes = source;
        EXPECT_FALSE(SetItemNbtDamage(bytes, 7))
            << "malformed item NBT is rejected without partially replacing data";
        EXPECT_EQ(bytes, source);
    }
}

TEST(ArmorDamage, KeepsExtraData) {
    using namespace perlin;
    CheckExtraPreservation(proto::ItemExtraDataWithBlockingTick{}, "shield extra data accepts damage");
    CheckExtraPreservation(proto::ItemExtraDataWithoutBlockingTick{}, "ordinary extra data accepts damage");
}

TEST(ArmorDamage, CreatesExtraData) {
    using namespace perlin;
    proto::ItemV4 item;
    EXPECT_FALSE(SetItemDamage(item, 7)) << "an empty armor slot does not acquire an item or NBT";
    EXPECT_TRUE(std::holds_alternative<std::monostate>(item.extra));
    item.networkId = 16;
    item.count = 1;
    net::context::SetShieldItemID(17);
    EXPECT_TRUE(SetItemDamage(item, 7)) << "ordinary item with no extra data acquires the correct variant";
    EXPECT_EQ(std::get<proto::ItemExtraDataWithoutBlockingTick>(item.extra).nbt->nbt.bytes, kDamage7);
    item.extra = {};
    item.networkId = 17;
    EXPECT_TRUE(SetItemDamage(item, 7)) << "shield with no extra data acquires its blocking-tick variant";
    EXPECT_EQ(std::get<proto::ItemExtraDataWithBlockingTick>(item.extra).nbt->nbt.bytes, kDamage7);
    net::context::SetShieldItemID(-1);
}

TEST(ArmorDamage, KeepsBrokenNbtOfAnItem) {
    using namespace perlin;
    proto::ItemV4 item;
    item.networkId = 1;
    item.count = 1;
    proto::ItemExtraDataWithoutBlockingTick extra;
    extra.hasNbt = proto::ItemExtraDataWithoutBlockingTickHasNbt::True;
    extra.nbt.emplace();
    extra.nbt->version = 1;
    extra.nbt->nbt.bytes = {10, 0, 0, 3};
    item.extra = extra;
    EXPECT_FALSE(SetItemDamage(item, 3))
        << "malformed raw NBT is retained when an authoritative update cannot be applied";
    EXPECT_EQ(std::get<proto::ItemExtraDataWithoutBlockingTick>(item.extra).nbt->nbt.bytes,
              extra.nbt->nbt.bytes);
}
