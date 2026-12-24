#include "client/systems/multiplayer/bedrock/GameSession.hpp"
#include "client/systems/multiplayer/ItemNbtInfo.hpp"
#include "network/Stream.hpp"

#include <gtest/gtest.h>

namespace {
    template <class Packet> void Inject(perlin::GameSession& session, const Packet& packet) {
        session.InjectIncoming(Packet::kId, perlin::net::Encode(packet));
    }

    perlin::proto::ItemV4 ArmorItem(int16_t networkId, int32_t stackId, uint8_t damage) {
        using namespace perlin::proto;
        ItemV4 item;
        item.networkId = networkId;
        item.count = 1;
        item.hasStackId = true;
        item.stackId = stackId;
        ItemExtraDataWithoutBlockingTick extra;
        extra.hasNbt = ItemExtraDataWithoutBlockingTickHasNbt::True;
        extra.nbt.emplace();
        extra.nbt->version = 1;
        extra.nbt->nbt.bytes = {10, 0,   0,   3,   6,   0,   'D', 'a', 'm', 'a', 'g', 'e', damage, 0,
                                0,  0,   10,  7,   0,   'd', 'i', 's', 'p', 'l', 'a', 'y', 8,      4,
                                0,  'N', 'a', 'm', 'e', 5,   0,   'a', 'r', 'm', 'o', 'r', 0,      0};
        extra.canDestroy = {"minecraft:stone"};
        item.extra = std::move(extra);
        return item;
    }

    struct Rig {
        perlin::bedrock::GameSession session;
        std::vector<perlin::proto::ItemStackRequest> requests;
        std::vector<perlin::proto::TransactionUseItem> uses;
        int sends = 0;

        Rig() {
            using namespace perlin;
            session.BeginReplayMode("armor", 7, kBedrockProtocol);
            session.Observers().SetSentTap([this](uint32_t id, const std::vector<uint8_t>& body) {
                using namespace proto;
                ++sends;
                net::ReadStream stream(body.data(), body.size());
                if (id == ItemStackRequestPacket::kId) {
                    ItemStackRequestPacket packet;
                    EXPECT_TRUE(Read(stream, packet)) << "armor move request encodes fully";
                    EXPECT_EQ(stream.remaining(), 0);
                    requests.insert(requests.end(), packet.requests.begin(), packet.requests.end());
                } else if (id == InventoryTransactionPacket::kId) {
                    InventoryTransactionPacket packet;
                    EXPECT_TRUE(Read(stream, packet)) << "armor use transaction encodes fully";
                    EXPECT_EQ(stream.remaining(), 0);
                    if (const auto* use =
                            std::get_if<TransactionUseItem>(&packet.transaction.transactionData))
                        uses.push_back(*use);
                }
            });
            proto::ItemRegistryPacket registry;
            const char* names[]{"minecraft:iron_helmet", "minecraft:iron_chestplate",
                                "minecraft:iron_leggings", "minecraft:iron_boots"};
            for (int slot = 0; slot < 4; slot++) {
                proto::ItemstatesEntry item;
                item.name = names[slot];
                item.runtimeId = static_cast<int16_t>(10 + slot);
                registry.itemstates.push_back(std::move(item));
            }
            Inject(session, registry);
        }

        ~Rig() {
            session.Observers().SetSentTap({});
        }

        void AckLatest() {
            if (requests.empty())
                return;
            perlin::proto::ItemStackResponsePacket p;
            perlin::proto::ItemStackResponsesEntry response;
            response.status = perlin::proto::ItemStackResponsesEntryStatus::Ok;
            response.requestId = requests.back().requestId;
            response.containers.emplace();
            p.responses.push_back(response);
            Inject(session, p);
        }

        void Equip(uint64_t runtimeId = 7) {
            perlin::proto::MobArmorEquipmentPacket packet;
            packet.runtimeEntityId = runtimeId;
            packet.helmet = ArmorItem(10, 101, 7);
            packet.chestplate = ArmorItem(11, 102, 8);
            packet.leggings = ArmorItem(12, 103, 9);
            packet.boots = ArmorItem(13, 104, 10);
            Inject(session, packet);
        }

        void Damage(int slot, int16_t value) {
            perlin::proto::PlayerArmorDamagePacket packet;
            perlin::proto::ArmorDamageEntry entry;
            entry.armorSlot = static_cast<perlin::proto::ArmorDamageEntryArmorSlot>(slot);
            entry.damage = value;
            packet.entries.push_back(entry);
            Inject(session, packet);
        }
    };
}

namespace perlin::test {
    TEST(ArmorPackets, EquipmentDamageReplacesArmor) {
        Rig rig;
        rig.Equip();
        EXPECT_EQ(rig.session.Carried().inventory.armor[1].damage, 8)
            << "equipment packet installs armor NBT";
        const int sendsBeforeDamage = rig.sends;
        rig.Damage(1, 35);
        rig.Damage(1, 35);
        rig.Damage(0, 12);
        EXPECT_EQ(rig.session.Carried().inventory.armor[0].damage, 12)
            << "authoritative armor damage replaces the selected slots without accumulation";
        EXPECT_EQ(rig.session.Carried().inventory.armor[1].damage, 35);
        EXPECT_EQ(rig.session.Carried().inventory.armor[2].damage, 9);
        EXPECT_EQ(rig.sends, sendsBeforeDamage) << "receiving authoritative armor damage sends no echo";

        rig.session.InjectIncoming(proto::PlayerArmorDamagePacket::kId, {1, 2});
        EXPECT_EQ(rig.session.Carried().inventory.armor[1].damage, 35)
            << "truncated armor update does not change equipment";

        proto::InventorySlotPacket offhand;
        offhand.windowId = proto::WindowIDVarint::Offhand;
        offhand.item = ArmorItem(10, 199, 21);
        Inject(rig.session, offhand);
        rig.Damage(4, 70);
        rig.Damage(-1, 70);
        rig.Damage(255, 70);
        EXPECT_EQ(rig.session.Carried().inventory.offhand.damage, 21)
            << "body and invalid armor slots cannot alias offhand or another player slot";
        EXPECT_EQ(rig.session.Carried().inventory.armor[0].damage, 12);
        rig.Equip(999);
        EXPECT_EQ(rig.session.Carried().inventory.armor[1].damage, 35)
            << "another actor's equipment does not replace local armor";

        rig.session.Inventory().ClickSlot(perlin::inventory::kArmor0 + 1, false);
        rig.AckLatest();
        rig.session.Inventory().ClickSlot(0, false);
        rig.AckLatest();
        ASSERT_EQ(rig.requests.size(), 2)
            << "moving equipment uses the raw network stack installed by MobArmorEquipment";
        ASSERT_EQ(rig.requests[0].actions.size(), 1);
        EXPECT_EQ(rig.requests[0].actions[0].source.slotType.containerId, proto::ContainerSlotType::Armor);
        EXPECT_EQ(rig.requests[0].actions[0].source.slot, 1);
        EXPECT_EQ(rig.requests[0].actions[0].source.stackId, 102);
        const float eye[]{0, 65, 0};
        EXPECT_TRUE(rig.session.Actions().SendUseItemInAir(eye, false))
            << "moved armor can participate in a later transaction";
        EXPECT_EQ(rig.uses.size(), 1) << "later item-use transaction is captured";
        if (rig.uses.size() == 1) {
            const auto& held = rig.uses[0].heldItem;
            const auto* extra = std::get_if<proto::ItemExtraDataWithoutBlockingTick>(&held.extra);
            EXPECT_EQ(held.networkId, 11)
                << "moved armor keeps its identity and goes by the request that moved it last";
            EXPECT_EQ(held.count, 1);
            EXPECT_TRUE(held.hasStackId);
            EXPECT_EQ(held.stackId, rig.requests[1].requestId);
            ASSERT_TRUE(extra) << "subsequent transaction carries corrected damage and unrelated NBT intact";
            EXPECT_TRUE(extra->nbt);
            EXPECT_EQ(ParseItemNbt(extra->nbt->nbt.bytes).damage, 35);
            EXPECT_EQ(ParseItemNbt(extra->nbt->nbt.bytes).customName, "armor");
            EXPECT_EQ(extra->canDestroy, std::vector<std::string>{"minecraft:stone"});
        }
    }

    TEST(ArmorPackets, ZeroDamageRepairsArmor) {
        Rig rig;
        rig.Equip();
        rig.Damage(0, 0);
        EXPECT_EQ(rig.session.Carried().inventory.armor[0].damage, 0)
            << "zero absolute damage repairs armor without deleting it";
        EXPECT_EQ(rig.session.Carried().inventory.armor[0].count, 1);
        rig.Damage(0, 32767);
        EXPECT_EQ(rig.session.Carried().inventory.armor[0].damage, 32767)
            << "absolute armor update does not synthesize item breakage at a local durability limit";
        EXPECT_EQ(rig.session.Carried().inventory.armor[0].count, 1);
        proto::MobArmorEquipmentPacket clear;
        clear.runtimeEntityId = 7;
        Inject(rig.session, clear);
        rig.Damage(0, 5);
        EXPECT_TRUE(rig.session.Carried().inventory.armor[0].Empty())
            << "damage does not populate an empty armor slot";
        rig.session.Inventory().ClickSlot(perlin::inventory::kArmor0, false);
        EXPECT_TRUE(rig.requests.empty()) << "clearing equipment clears its raw inventory stack too";
    }

    TEST(ArmorPackets, LegacyInventoryIgnoresArmorDamage) {
        Rig rig;
        rig.Equip();
        proto::StartGamePacket start;
        start.runtimeEntityId = 7;
        start.serverAuthoritativeInventory = false;
        Inject(rig.session, start);
        rig.Damage(0, 88);
        EXPECT_EQ(rig.session.Carried().inventory.armor[0].damage, 7)
            << "authoritative armor update is inactive in legacy inventory mode";
        start.serverAuthoritativeInventory = true;
        Inject(rig.session, start);
        rig.Damage(0, 88);
        EXPECT_EQ(rig.session.Carried().inventory.armor[0].damage, 88)
            << "enabling stack-request inventory enables authoritative armor updates";
    }

    TEST(ArmorPackets, OnlyEnchantedLayersGlint) {
        Rig rig;
        rig.session.Entities().AddEntity(9, 90, "minecraft:zombie", {}, 0, 0, 0, 0, 1, 0, 0, 0);
        proto::MobArmorEquipmentPacket packet;
        packet.runtimeEntityId = 9;
        packet.chestplate = ArmorItem(11, 102, 3);
        auto& enchants =
            std::get<proto::ItemExtraDataWithoutBlockingTick>(packet.chestplate.extra).nbt->nbt.bytes;
        enchants.insert(enchants.end() - 1, {9, 4,   0,   'e', 'n', 'c', 'h', 10, 1,   0,   0,   0, 2, 2,
                                             0, 'i', 'd', 0,   0,   2,   3,   0,  'l', 'v', 'l', 1, 0, 0});
        Inject(rig.session, packet);
        entity::Entity actor;
        EXPECT_TRUE(rig.session.Entities().Find(9, actor)) << "only the enchanted armor layer has a glint";
        EXPECT_TRUE(actor.armorEnchanted[1]);
        EXPECT_FALSE(actor.armorEnchanted[0]);
        packet.chestplate = ArmorItem(11, 103, 1);
        Inject(rig.session, packet);
        EXPECT_TRUE(rig.session.Entities().Find(9, actor))
            << "replacing an enchanted stack clears that armor slot's glint";
        EXPECT_FALSE(actor.armorEnchanted[1]);
    }
}
