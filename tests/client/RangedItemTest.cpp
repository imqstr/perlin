#include "client/systems/multiplayer/bedrock/GameSession.hpp"
#include "client/systems/player/AmmoRules.hpp"
#include "client/systems/multiplayer/ItemNbtInfo.hpp"
#include "world/item/Items.hpp"
#include "network/Stream.hpp"

#include <gtest/gtest.h>
#include <string_view>
#include <optional>
#include <vector>

namespace {
    using namespace perlin;

    proto::ItemV4 Item(int16_t id, int32_t stackId, std::string_view projectile = {}, uint8_t count = 1) {
        proto::ItemV4 item;
        item.networkId = id;
        item.count = count;
        item.hasStackId = true;
        item.stackId = stackId;
        proto::ItemExtraDataWithoutBlockingTick extra;
        if (!projectile.empty()) {
            extra.hasNbt = proto::ItemExtraDataWithoutBlockingTickHasNbt::True;
            extra.nbt.emplace();
            extra.nbt->version = 1;
            auto& bytes = extra.nbt->nbt.bytes;
            bytes = {10,  0,   0,   10,  11,
                     0,   'c', 'h', 'a', 'r',
                     'g', 'e', 'd', 'I', 't',
                     'e', 'm', 8,   4,   0,
                     'N', 'a', 'm', 'e', static_cast<uint8_t>(projectile.size()),
                     0};
            bytes.insert(bytes.end(), projectile.begin(), projectile.end());
            bytes.insert(bytes.end(), {1, 5,   0,   'C', 'o', 'u', 'n', 't', 1, 2, 6,
                                       0, 'D', 'a', 'm', 'a', 'g', 'e', 5,   0, 0, 0});
        }
        item.extra = std::move(extra);
        return item;
    }

    proto::ItemV4 EnchantedItem(int16_t id, int32_t stackId, int16_t enchant, int16_t level,
                                std::optional<int32_t> damage = std::nullopt, bool stored = false,
                                uint8_t damageType = 3, std::optional<int16_t> secondLevel = std::nullopt) {
        auto item = Item(id, stackId);
        proto::ItemExtraDataWithoutBlockingTick extra;
        extra.hasNbt = proto::ItemExtraDataWithoutBlockingTickHasNbt::True;
        extra.nbt.emplace();
        extra.nbt->version = 1;
        auto& bytes = extra.nbt->nbt.bytes;
        bytes.reserve(128);
        bytes = {10, 0, 0, 9};
        const std::string_view name = stored ? "StoredEnchantments" : "ench";
        bytes.push_back(static_cast<uint8_t>(name.size()));
        bytes.push_back(0);
        bytes.insert(bytes.end(), name.begin(), name.end());
        bytes.insert(bytes.end(), {10, static_cast<uint8_t>(secondLevel ? 2 : 1), 0, 0, 0});
        const auto appendEnchant = [&](int16_t value) {
            bytes.insert(bytes.end(), {2, 2, 0, 'i', 'd', static_cast<uint8_t>(enchant),
                                       static_cast<uint8_t>(enchant >> 8), 2, 3, 0, 'l', 'v', 'l',
                                       static_cast<uint8_t>(value), static_cast<uint8_t>(value >> 8), 0});
        };
        appendEnchant(level);
        if (secondLevel)
            appendEnchant(*secondLevel);
        if (damage) {
            bytes.insert(bytes.end(), {damageType, 6, 0, 'D', 'a', 'm', 'a', 'g', 'e'});
            for (int shift = 0; shift < (damageType == 2 ? 16 : 32); shift += 8)
                bytes.push_back(static_cast<uint8_t>(static_cast<uint32_t>(*damage) >> shift));
        }
        bytes.push_back(0);
        item.extra = std::move(extra);
        return item;
    }

    struct Rig {
        bedrock::GameSession session;
        Equipment equipped;
        std::vector<proto::TransactionUseItem> sentUses;
        std::vector<proto::TransactionTransactionDataCase2> sentReleases;
        bool decoded = true;

        explicit Rig(int protocol) {
            session.BeginReplayMode("ranged-items", 7, protocol);
            session.Observers().SetSentTap([this](uint32_t id, const std::vector<uint8_t>& body) {
                if (id != proto::InventoryTransactionPacket::kId)
                    return;
                proto::InventoryTransactionPacket packet;
                net::ReadStream stream(body.data(), body.size());
                decoded &= proto::Read(stream, packet) && stream.remaining() == 0;
                if (const auto* use =
                        std::get_if<proto::TransactionUseItem>(&packet.transaction.transactionData))
                    sentUses.push_back(*use);
                if (const auto* release = std::get_if<proto::TransactionTransactionDataCase2>(
                        &packet.transaction.transactionData))
                    sentReleases.push_back(*release);
            });
            proto::ItemRegistryPacket registry;
            int16_t id = 10;
            for (const char* name : {"minecraft:crossbow", "minecraft:arrow", "minecraft:firework_rocket",
                                     "minecraft:bow", "minecraft:trident", "test:bolt", "minecraft:stone"}) {
                proto::ItemstatesEntry entry;
                entry.name = name;
                entry.runtimeId = id++;
                registry.itemstates.push_back(std::move(entry));
            }
            proto::ItemstatesEntry air;
            air.name = "minecraft:air";
            air.runtimeId = 0;
            registry.itemstates.push_back(std::move(air));
            Inject(registry);
        }

        ~Rig() {
            session.Observers().SetSentTap({});
        }

        template <class Packet> void Inject(const Packet& packet) {
            const net::context::ScopedSettings context({session.Connection().Protocol(), -1});
            session.InjectIncoming(Packet::kId, net::Encode(packet));
        }

        void Slot(uint32_t slot, const proto::ItemV4& item, bool offhand = false) {
            proto::InventorySlotPacket packet;
            packet.windowId = offhand ? proto::WindowIDVarint::Offhand : proto::WindowIDVarint::Inventory;
            packet.slot = slot;
            packet.item = item;
            Inject(packet);
        }

        bool Ammo(std::string weapon = "minecraft:crossbow") {
            return detail::HasAmmo(equipped, &session, weapon);
        }
    };
}

namespace perlin::test {
    class RangedItem : public testing::TestWithParam<int> {};
    INSTANTIATE_TEST_SUITE_P(Protocols, RangedItem, testing::Values(944, 2193, kBedrockProtocol),
                             testing::PrintToStringParamName());

    TEST_P(RangedItem, BowRelease) {
        const int protocol = GetParam();
        Rig rig(protocol);
        rig.Slot(0, Item(13, 110));
        rig.Slot(0, Item(11, 111), true);
        EXPECT_TRUE(rig.Ammo("minecraft:bow"))
            << "authoritative offhand arrows permit bow draw even before HUD sync";
        const float bowEye[]{0, 65, 0};
        EXPECT_TRUE(rig.session.Actions().SendReleaseItem(bowEye))
            << "bow release is an encoded item-release transaction";
        EXPECT_TRUE(rig.decoded);
        EXPECT_EQ(rig.sentReleases.size(), 1);
        if (!rig.sentReleases.empty()) {
            const auto& release = rig.sentReleases.back();
            const auto& held = release.heldItem;
            EXPECT_EQ(release.actionType, proto::TransactionTransactionDataCase2ActionType::Release)
                << "bow release follows the profile's held-item descriptor policy";
            EXPECT_EQ(held.networkId, 13);
            EXPECT_TRUE(protocol == 2193 ? !held.hasStackId && !held.stackId
                                         : held.hasStackId && held.stackId == 110);
        }
        rig.Slot(0, {}, true);
        rig.equipped.offhand.name = "minecraft:arrow";
        rig.equipped.offhand.count = 1;
        EXPECT_FALSE(rig.Ammo("minecraft:bow")) << "stale offhand arrows cannot authorize a bow draw";
        rig.equipped.offhand = {};
    }

    TEST_P(RangedItem, UnloadedCrossbow) {
        const int protocol = GetParam();
        Rig rig(protocol);
        rig.Slot(0, Item(10, 101));
        EXPECT_FALSE(rig.Ammo())
            << "an unloaded survival crossbow without inventory ammo cannot start charging";
        EXPECT_FALSE(rig.session.HeldItemIsChargedCrossbow());
        EXPECT_TRUE(rig.session.CanStartUsingHeldItem(false))
            << "unloaded crossbow startup remains separate from the inventory ammo check";
        rig.Slot(0, EnchantedItem(10, 101, 35, 3));
        EXPECT_EQ(rig.session.Carried().inventory.hotbar[0].crossbow.quickCharge, 3)
            << "the crossbow appearance uses active Quick Charge from incoming inventory data";
        rig.Slot(0, EnchantedItem(10, 101, 35, 3, std::nullopt, true));
        EXPECT_EQ(rig.session.Carried().inventory.hotbar[0].crossbow.quickCharge, 0)
            << "stored enchantments do not change the draw animation";
    }

    TEST_P(RangedItem, LoadedCrossbow) {
        const int protocol = GetParam();
        Rig rig(protocol);
        for (const std::string_view projectile : {"minecraft:arrow", "minecraft:firework_rocket"}) {
            const auto loaded = Item(10, 101, projectile);
            rig.Slot(0, loaded);
            const auto view = rig.session.Carried().inventory.hotbar[0];
            EXPECT_EQ(view.crossbow.projectile,
                      (projectile == "minecraft:arrow" ? CrossbowState::Projectile::Arrow
                                                       : CrossbowState::Projectile::Rocket))
                << "crossbow appearance distinguishes loaded arrows from rockets";
            EXPECT_EQ(view.name, "minecraft:crossbow")
                << "incoming slot metadata preserves charged projectile separately from the crossbow";
            EXPECT_EQ(view.chargedItemName, projectile);
            EXPECT_EQ(view.chargedItemCount, 1);
            EXPECT_TRUE(view.customName.empty());
            EXPECT_EQ(view.damage, 0);
            EXPECT_TRUE(rig.Ammo()) << "a loaded crossbow can fire without a spare inventory projectile";
            EXPECT_TRUE(rig.session.HeldItemIsChargedCrossbow());
            EXPECT_FALSE(rig.session.CanStartUsingHeldItem(false))
                << "a loaded crossbow fires without beginning another held charge";
            const float eye[]{0, 65, 0};
            const size_t before = rig.sentUses.size();
            EXPECT_TRUE(rig.session.Actions().SendUseItemInAir(eye, false))
                << "loaded crossbow use reaches a fully encoded inventory transaction";
            EXPECT_TRUE(rig.decoded);
            EXPECT_EQ(rig.sentUses.size(), before + 1);
            if (rig.sentUses.size() == before + 1) {
                const auto& held = rig.sentUses.back().heldItem;
                const auto* extra = std::get_if<proto::ItemExtraDataWithoutBlockingTick>(&held.extra);
                const bool netId = protocol == 2193 ? !held.hasStackId && !held.stackId
                                                    : held.hasStackId && held.stackId == 101;
                EXPECT_EQ(held.networkId, 10)
                    << "the transaction retains loaded projectile NBT and the profile's descriptor ID inclusion";
                EXPECT_TRUE(netId);
                ASSERT_TRUE(extra);
                EXPECT_TRUE(extra->nbt);
                EXPECT_EQ(ParseItemNbt(extra->nbt->nbt.bytes).chargedItemName, projectile);
            }
        }
        rig.Slot(0, Item(10, 101));
        EXPECT_FALSE(rig.Ammo()) << "an authoritative unloaded replacement clears previous charge readiness";
        EXPECT_FALSE(rig.session.HeldItemIsChargedCrossbow());
        rig.Slot(9, Item(11, 102));
        EXPECT_TRUE(rig.Ammo()) << "a main-inventory arrow still permits charging an unloaded crossbow";
        EXPECT_FALSE(rig.session.HeldItemIsChargedCrossbow());
        rig.Slot(9, {});
    }

    TEST_P(RangedItem, OnlyRegisteredItemsCount) {
        const int protocol = GetParam();
        Rig rig(protocol);
        rig.Slot(0, Item(10, 101, "test:missing"));
        EXPECT_FALSE(rig.Ammo()) << "unregistered loaded-item metadata does not resolve a charged stack";
        EXPECT_FALSE(rig.session.HeldItemIsChargedCrossbow());
        for (const std::string_view name : {"test:bolt", "minecraft:stone"}) {
            rig.Slot(0, Item(10, 101, name));
            EXPECT_TRUE(rig.Ammo())
                << "registered non-air charged items are recognized independently of shooting semantics";
            EXPECT_TRUE(rig.session.HeldItemIsChargedCrossbow());
            EXPECT_FALSE(rig.session.CanStartUsingHeldItem(false));
        }
        rig.Slot(0, Item(10, 101, "minecraft:air"));
        EXPECT_FALSE(rig.Ammo())
            << "air never becomes a loaded projectile despite being in the item registry";
        EXPECT_FALSE(rig.session.HeldItemIsChargedCrossbow());
        rig.Slot(0, Item(13, 103, "minecraft:arrow"));
        EXPECT_FALSE(rig.Ammo("minecraft:bow"))
            << "chargedItem metadata on a bow does not bypass its ammo requirement";
        EXPECT_FALSE(rig.session.HeldItemIsChargedCrossbow());
    }

    TEST_P(RangedItem, OffhandCrossbow) {
        const int protocol = GetParam();
        Rig rig(protocol);
        rig.Slot(0, Item(10, 101));
        rig.Slot(0, Item(10, 104, "minecraft:arrow"), true);
        EXPECT_FALSE(rig.Ammo())
            << "an offhand loaded crossbow does not mark the selected unloaded crossbow ready";
        rig.session.Carried().useOffhand = true;
        EXPECT_TRUE(rig.Ammo())
            << "an offhand use queries the same loaded item selected by its transaction path";
        EXPECT_TRUE(rig.session.HeldItemIsChargedCrossbow());
        rig.Slot(0, {}, true);
        EXPECT_FALSE(rig.Ammo()) << "clearing the authoritative offhand stack clears its loaded readiness";
        EXPECT_FALSE(rig.session.HeldItemIsChargedCrossbow());
        rig.session.Carried().useOffhand = false;
    }

    TEST_P(RangedItem, QuickChargeLevels) {
        const int protocol = GetParam();
        Rig rig(protocol);
        for (int level : {0, 1, 2, 3}) {
            rig.Slot(0, EnchantedItem(10, 105, 35, static_cast<int16_t>(level)));
            const auto view = rig.session.Carried().inventory.hotbar[0];
            ASSERT_EQ(view.enchants.size(), 1)
                << "authoritative Quick Charge enchantment supplies the native crossbow duration";
            EXPECT_EQ(view.enchants[0], (std::pair{35, level}));
            EXPECT_EQ(rig.session.HeldItemEnchantLevel(35), level);
            EXPECT_EQ(items::useTicks(items::find(view.name), rig.session.HeldItemEnchantLevel(35)),
                      25 - 5 * level);
        }
        rig.Slot(0, EnchantedItem(10, 105, 35, 3, std::nullopt, true));
        EXPECT_EQ(rig.session.HeldItemEnchantLevel(35), 0)
            << "stored enchantments cannot change the crossbow's active use duration";
        rig.Slot(0, EnchantedItem(10, 105, 35, 1, std::nullopt, false, 3, 3));
        EXPECT_EQ(rig.session.HeldItemEnchantLevel(35), 1)
            << "duplicate active enchantments use the first list entry rather than the maximum";
        rig.Slot(0, EnchantedItem(10, 105, 0x123, -1));
        EXPECT_EQ(rig.session.HeldItemEnchantLevel(35), -1)
            << "native enchant loading narrows ids to a byte and preserves signed short levels";
        EXPECT_EQ(items::useTicks(items::find("minecraft:crossbow"), rig.session.HeldItemEnchantLevel(35)),
                  25);
        rig.Slot(0, {}, true);
        rig.session.Carried().useOffhand = true;
        EXPECT_EQ(rig.session.HeldItemEnchantLevel(35), 0)
            << "an empty selected offhand cannot inherit main-hand enchantments";
        rig.session.Carried().useOffhand = false;
    }

    TEST_P(RangedItem, RiptideNeedsWater) {
        const int protocol = GetParam();
        Rig rig(protocol);
        rig.Slot(0, Item(14, 106));
        EXPECT_TRUE(rig.session.CanStartUsingHeldItem(false))
            << "an undamaged trident without Riptide can start use while dry";
        rig.Slot(0, EnchantedItem(14, 106, 30, 3));
        EXPECT_FALSE(rig.session.CanStartUsingHeldItem(false))
            << "Riptide requires water or rain before held use begins";
        EXPECT_TRUE(rig.session.CanStartUsingHeldItem(true));
        rig.Slot(0, EnchantedItem(14, 106, 30, 0));
        EXPECT_TRUE(rig.session.CanStartUsingHeldItem(false))
            << "a zero Riptide level does not impose the wet-start restriction";
        rig.Slot(0, EnchantedItem(14, 106, 30, 3, std::nullopt, true));
        EXPECT_TRUE(rig.session.CanStartUsingHeldItem(false))
            << "stored enchantment metadata does not activate Riptide on a trident";
    }

    TEST_P(RangedItem, TridentDamageLimit) {
        const int protocol = GetParam();
        Rig rig(protocol);
        for (const auto& [damage, allowed] :
             {std::pair{249, true}, std::pair{250, false}, std::pair{251, false}, std::pair{-1, true},
              std::pair{65535, true}, std::pair{65536, true}}) {
            rig.Slot(0, EnchantedItem(14, 106, 30, 0, damage));
            EXPECT_EQ(rig.session.CanStartUsingHeldItem(false), allowed)
                << "trident startup uses the native signed-short Damage comparison at250";
        }
        rig.Slot(0, EnchantedItem(14, 106, 30, 0, 250, false, 2));
        EXPECT_TRUE(rig.session.CanStartUsingHeldItem(false))
            << "a non-IntTag Damage does not satisfy the native trident damage getter";
    }

    TEST_P(RangedItem, OffhandTrident) {
        const int protocol = GetParam();
        Rig rig(protocol);
        rig.Slot(0, Item(14, 106));
        rig.Slot(0, EnchantedItem(14, 107, 30, 1), true);
        EXPECT_TRUE(rig.session.CanStartUsingHeldItem(false))
            << "an offhand Riptide enchantment does not restrict the main-hand trident";
        rig.session.Carried().useOffhand = true;
        EXPECT_FALSE(rig.session.CanStartUsingHeldItem(false))
            << "offhand trident startup uses that hand's active enchantment";
        EXPECT_TRUE(rig.session.CanStartUsingHeldItem(true));
        EXPECT_EQ(rig.session.HeldItemEnchantLevel(30), 1);
    }
}
