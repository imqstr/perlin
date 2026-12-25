#include "MovementProtocolFixtures.hpp"
#include "client/systems/multiplayer/bedrock/GameSession.hpp"
#include "network/Stream.hpp"

#include <gtest/gtest.h>
#include <algorithm>
#include <cstdint>
#include <functional>
#include <optional>
#include <string>
#include <utility>
#include <variant>
#include <vector>

namespace {
    using namespace perlin;

    proto::ItemV4 Item(int16_t id, uint16_t count, int32_t stackId) {
        proto::ItemV4 item;
        item.networkId = id;
        item.count = count;
        item.hasStackId = true;
        item.stackId = stackId;
        proto::ItemExtraDataWithoutBlockingTick extra;
        extra.hasNbt = proto::ItemExtraDataWithoutBlockingTickHasNbt::True;
        extra.nbt.emplace();
        extra.nbt->version = 1;
        // An unrelated root tag must survive prediction and rollback verbatim.
        extra.nbt->nbt.bytes = {10, 0, 0, 3, 4, 0, 't', 'e', 's', 't', 42, 0, 0, 0, 0};
        item.extra = std::move(extra);
        return item;
    }

    struct Rig {
        bedrock::GameSession session;
        std::vector<proto::ItemStackRequest> requests;
        std::vector<proto::Transaction> transactions;
        std::vector<proto::MobEquipmentPacket> equipment;
        std::vector<uint32_t> packetIds;
        std::function<void()> duringUseSend;

        Rig(int protocol) {
            session.BeginReplayMode("item-use-packets", 7, protocol);
            MovementProtocolTestAccess::SetUniqueId(session, 71);
            session.Observers().SetSentTap([this](uint32_t id, const std::vector<uint8_t>& bytes) {
                packetIds.push_back(id);
                net::ReadStream stream(bytes.data(), bytes.size());
                if (id == proto::ItemStackRequestPacket::kId) {
                    proto::ItemStackRequestPacket packet;
                    const bool ok = proto::Read(stream, packet) && stream.remaining() == 0;
                    EXPECT_TRUE(ok) << "outgoing inventory request decodes completely";
                    if (ok)
                        requests.insert(requests.end(), packet.requests.begin(), packet.requests.end());
                } else if (id == proto::MobEquipmentPacket::kId) {
                    proto::MobEquipmentPacket packet;
                    const bool ok = proto::Read(stream, packet) && stream.remaining() == 0;
                    EXPECT_TRUE(ok) << "outgoing held item change decodes completely";
                    if (ok)
                        equipment.push_back(std::move(packet));
                } else if (id == proto::InventoryTransactionPacket::kId) {
                    proto::InventoryTransactionPacket packet;
                    const bool ok = proto::Read(stream, packet) && stream.remaining() == 0;
                    EXPECT_TRUE(ok) << "outgoing use transaction decodes completely";
                    if (ok)
                        transactions.push_back(std::move(packet.transaction));
                    if (duringUseSend)
                        duringUseSend();
                }
            });
            proto::ItemRegistryPacket registry;
            int16_t id = 10;
            for (const char* name :
                 {"minecraft:arrow", "minecraft:saddle", "minecraft:wind_charge", "minecraft:ender_pearl",
                  "minecraft:chainmail_leggings", "minecraft:iron_leggings", "minecraft:player_head"}) {
                proto::ItemstatesEntry entry;
                entry.name = name;
                entry.runtimeId = id++;
                registry.itemstates.push_back(std::move(entry));
            }
            Inject(registry);
        }

        ~Rig() {
            session.Observers().SetSentTap({});
        }

        template <class Packet> bool Inject(const Packet& packet) {
            const net::context::ScopedSettings context({session.Connection().Protocol(), -1});
            std::vector<uint8_t> bytes;
            const bool ok = net::EncodeChecked(packet, bytes);
            EXPECT_TRUE(ok) << "incoming item fixture encodes for the selected profile";
            if (ok)
                session.InjectIncoming(Packet::kId, bytes);
            return ok;
        }

        void Slot(int window, int slot, const proto::ItemV4& item,
                  std::optional<proto::ContainerSlotType> type = std::nullopt) {
            proto::InventorySlotPacket packet;
            packet.windowId = static_cast<proto::WindowIDVarint>(window);
            packet.slot = static_cast<uint32_t>(slot);
            packet.item = item;
            if (type) {
                packet.container.emplace();
                packet.container->containerId = *type;
            }
            Inject(packet);
        }

        void
        AckLatest(proto::ItemStackResponsesEntryStatus status = proto::ItemStackResponsesEntryStatus::Ok) {
            if (requests.empty())
                return;
            proto::ItemStackResponsePacket p;
            proto::ItemStackResponsesEntry response;
            response.requestId = requests.back().requestId;
            response.status = status;
            if (status == proto::ItemStackResponsesEntryStatus::Ok)
                response.containers.emplace();
            p.responses.push_back(response);
            Inject(p);
        }

        void Instabuild(bool enabled) {
            proto::UpdateAbilitiesPacket packet;
            packet.entityUniqueId = 71;
            proto::AbilityLayers layer;
            layer.type = proto::AbilityLayersType::Base;
            layer.allowed = 1u << 11;
            layer.enabled = enabled ? 1u << 11 : 0;
            packet.abilities.push_back(layer);
            Inject(packet);
            EXPECT_EQ(session.Player().Instabuild(), enabled)
                << "the incoming layered ability supplies Instabuild to item use";
        }
    };
}

namespace perlin::test {
    TEST(ItemUsePackets, ArmorSwap) {
        const float eye[3] = {0, 2, 0};
        for (const bool occupied : {false, true}) {
            Rig rig(kBedrockProtocol);
            rig.Slot(0, 4, Item(14, 1, 61));
            if (occupied)
                rig.Slot(120, 2, Item(15, 1, 62));
            rig.session.Inventory().SelectHotbarSlot(4);
            EXPECT_TRUE(rig.session.Actions().SendUseItemInAir(eye, false))
                << "right-click armor produces one use transaction";
            EXPECT_EQ(rig.transactions.size(), 1);
            if (rig.transactions.empty())
                continue;
            const auto& transaction = rig.transactions.back();
            const auto* use = std::get_if<proto::TransactionUseItem>(&transaction.transactionData);
            ASSERT_TRUE(use) << "armor use describes the held stack before the equip";
            EXPECT_EQ(use->actionType, proto::TransactionUseItemActionType::ClickAir);
            EXPECT_EQ(use->heldItem.networkId, 14);
            EXPECT_EQ(use->hotbarSlot, 4);
            EXPECT_EQ(transaction.actions.size(), 2) << "armor use reports changes to both slots";
            if (transaction.actions.size() == 2) {
                const auto& armor = transaction.actions[0];
                const auto& hand = transaction.actions[1];
                EXPECT_EQ(armor.windowId, 120)
                    << "armor use moves the legs item and returns the previous equipment to the selected slot";
                EXPECT_EQ(armor.slot, 2);
                EXPECT_EQ(armor.oldItem.networkId, (occupied ? 15 : 0));
                EXPECT_EQ(armor.newItem.networkId, 14);
                EXPECT_EQ(hand.windowId, 0);
                EXPECT_EQ(hand.slot, 4);
                EXPECT_EQ(hand.oldItem.networkId, 14);
                EXPECT_EQ(hand.newItem.networkId, (occupied ? 15 : 0));
            }
            const auto& legacy = transaction.legacy;
            EXPECT_LT(legacy.legacyRequestId, 0)
                << "legacy request records the nonempty changed destinations";
            EXPECT_EQ(legacy.legacyRequestId % 2, 0);
            ASSERT_TRUE(legacy.legacyTransactions);
            EXPECT_EQ(legacy.legacyTransactions->size(), (occupied ? 2 : 1));
            if (legacy.legacyTransactions && !legacy.legacyTransactions->empty()) {
                const auto& armor = legacy.legacyTransactions->front();
                EXPECT_EQ(armor.containerId, 6)
                    << "the legacy request identifies the armor container and legs slot";
                ASSERT_EQ(armor.changedSlots.size(), 1);
                EXPECT_EQ(armor.changedSlots.front().slotId, 2);
            }
            const auto inventory = rig.session.Carried().inventory;
            EXPECT_EQ(inventory.armor[2].name, "minecraft:chainmail_leggings")
                << "local armor and hotbar reflect the equip together";
            EXPECT_EQ(inventory.hotbar[4].name, (occupied ? "minecraft:iron_leggings" : ""));
        }
    }

    TEST(ItemUsePackets, StackedHeadEquipsOne) {
        const float eye[3] = {0, 2, 0};
        Rig rig(kBedrockProtocol);
        rig.Slot(0, 4, Item(16, 3, 61));
        rig.session.Inventory().SelectHotbarSlot(4);
        EXPECT_TRUE(rig.session.Actions().SendUseItemInAir(eye, false)) << "use a stacked wearable";
        const auto inventory = rig.session.Carried().inventory;
        EXPECT_EQ(inventory.armor[0].name, "minecraft:player_head")
            << "equip only one wearable head and keep the remainder in the hand";
        EXPECT_EQ(inventory.armor[0].count, 1);
        EXPECT_EQ(inventory.hotbar[4].count, 2);
    }

    TEST(ItemUsePackets, LockedArmorStays) {
        const float eye[3] = {0, 2, 0};
        Rig rig(kBedrockProtocol);
        auto locked = Item(14, 1, 61);
        auto& data = std::get<proto::ItemExtraDataWithoutBlockingTick>(locked.extra).nbt->nbt.bytes;
        const std::string tag = "minecraft:item_lock";
        data = {10, 0, 0, 1, static_cast<uint8_t>(tag.size()), 0};
        data.insert(data.end(), tag.begin(), tag.end());
        data.insert(data.end(), {1, 0});
        rig.Slot(0, 4, locked);
        rig.session.Inventory().SelectHotbarSlot(4);
        rig.session.Actions().SendUseItemInAir(eye, false);
        ASSERT_EQ(rig.transactions.size(), 1) << "a slot-locked wearable does not change armor or hotbar";
        EXPECT_TRUE(rig.transactions.back().actions.empty());
        EXPECT_TRUE(rig.session.Carried().inventory.armor[2].Empty());
    }

    TEST(ItemUsePackets, CurseOfBinding) {
        const float eye[3] = {0, 2, 0};
        for (const bool creative : {false, true}) {
            Rig rig(kBedrockProtocol);
            if (creative)
                rig.Inject(proto::SetPlayerGameTypePacket{proto::GameMode::Creative});
            auto worn = Item(15, 1, 62);
            std::get<proto::ItemExtraDataWithoutBlockingTick>(worn.extra).nbt->nbt.bytes = {
                10, 0, 0,   9,   4,  0, 'e', 'n', 'c', 'h', 10,  1,   0, 0, 0, 2,
                2,  0, 'i', 'd', 27, 0, 2,   3,   0,   'l', 'v', 'l', 1, 0, 0, 0};
            rig.Slot(120, 2, worn);
            rig.Slot(0, 4, Item(14, 1, 61));
            rig.session.Inventory().SelectHotbarSlot(4);
            rig.session.Actions().SendUseItemInAir(eye, false);
            ASSERT_EQ(rig.transactions.size(), 1)
                << "Curse of Binding blocks the wearable swap in survival and allows it in creative";
            EXPECT_EQ(rig.transactions.back().actions.size(), (creative ? 2 : 0));
        }
    }

    TEST(ItemUsePackets, ArmorUpdateBeatsThePrediction) {
        const float eye[3] = {0, 2, 0};
        Rig rig(kBedrockProtocol);
        rig.Slot(0, 4, Item(14, 1, 61));
        rig.session.Inventory().SelectHotbarSlot(4);
        rig.duringUseSend = [&] {
            rig.Slot(120, 2, Item(15, 1, 62));
        };
        rig.session.Actions().SendUseItemInAir(eye, false);
        const auto inventory = rig.session.Carried().inventory;
        EXPECT_EQ(inventory.armor[2].name, "minecraft:iron_leggings")
            << "an authoritative armor update prevents partial application of the predicted swap";
        EXPECT_EQ(inventory.hotbar[4].name, "minecraft:chainmail_leggings");
    }

    TEST(ItemUsePackets, ThrowableTransactions) {
        const float eye[3] = {0, 2, 0};
        for (int protocol : {944, 2193, kBedrockProtocol}) {
            for (int16_t itemId : {int16_t{12}, int16_t{13}}) {
                const std::string name = itemId == 12 ? "minecraft:wind_charge" : "minecraft:ender_pearl";
                const int duration = itemId == 12 ? 10 : 20;
                for (int scenario = 0; scenario < 4; ++scenario) {
                    const bool offhand = scenario == 3;
                    const bool instabuild = scenario == 2;
                    const uint16_t count = scenario == 1 || instabuild ? 1 : 3;
                    Rig rig(protocol);
                    rig.Instabuild(instabuild);
                    const auto before = Item(itemId, count, 61);
                    rig.Slot(offhand ? 119 : 0, offhand ? 0 : 4, before);
                    rig.session.Inventory().SelectHotbarSlot(4);
                    rig.session.Carried().useOffhand = offhand;
                    EXPECT_TRUE(rig.session.Actions().SendUseItemInAir(eye, false))
                        << "immediate throwable air use sends its inventory transaction";
                    EXPECT_EQ(rig.transactions.size(), 1)
                        << "an immediate use produces one complex transaction";
                    if (rig.transactions.empty())
                        continue;
                    const auto& transaction = rig.transactions.back();
                    const auto* use = std::get_if<proto::TransactionUseItem>(&transaction.transactionData);
                    // 944 has no hand field; the facade's default is MainHand. Offhand selection in
                    // that profile is still checked through its real container119 inventory action.
                    const auto wireHand = offhand && protocol >= 2193
                                              ? proto::TransactionUseItemHand::OffHand
                                              : proto::TransactionUseItemHand::MainHand;
                    ASSERT_TRUE(use)
                        << "air-use fields retain the pre-use stack, profile's hand field and native prediction/cooldown states";
                    EXPECT_EQ(use->heldItem.networkId, itemId);
                    EXPECT_EQ(use->heldItem.count, count);
                    EXPECT_EQ(use->hotbarSlot, (offhand ? 0 : 4));
                    EXPECT_EQ(use->hand, wireHand);
                    EXPECT_EQ(use->clientPrediction, proto::TransactionUseItemClientPrediction::Failure);
                    EXPECT_EQ(use->clientCooldownState, proto::TransactionUseItemClientCooldownState::Off);
                    const int remaining = count - (instabuild ? 0 : 1);
                    const auto inventory = rig.session.Carried().inventory;
                    EXPECT_EQ((offhand ? inventory.offhand.count : inventory.hotbar[4].count), remaining)
                        << "local use consumes only without Instabuild and starts cooldown only for a surviving stack";
                    EXPECT_EQ(rig.session.Cooldowns().Ticks(name), (remaining ? duration : 0));
                    ASSERT_EQ(transaction.actions.size(), (instabuild ? 0u : 1u))
                        << "only an actual count change adds an inventory action";
                    if (protocol == 2193) {
                        ASSERT_TRUE(use)
                            << "matched2193 client held-item descriptor omits its network stack ID on the wire";
                        EXPECT_FALSE(use->heldItem.hasStackId);
                        EXPECT_FALSE(use->heldItem.stackId);
                    }
                    if (!instabuild && !transaction.actions.empty()) {
                        const auto& action = transaction.actions[0];
                        EXPECT_EQ(action.sourceType, proto::TransactionActionsEntrySourceType::Container)
                            << "the count change is encoded as the exact old/new main-hand or offhand container action";
                        EXPECT_EQ(action.windowId, (offhand ? 119 : 0));
                        EXPECT_FALSE(action.flags);
                        EXPECT_EQ(action.slot, (offhand ? 0u : 4u));
                        EXPECT_EQ(action.oldItem.count, count);
                        EXPECT_EQ(action.newItem.count, remaining);
                        EXPECT_EQ(action.newItem.networkId, (remaining ? itemId : 0));
                        if (protocol == 2193) {
                            EXPECT_FALSE(action.oldItem.hasStackId)
                                << "matched2193 client action descriptors omit IDs while raw prediction retains them";
                            EXPECT_FALSE(action.oldItem.stackId);
                            EXPECT_FALSE(action.newItem.hasStackId);
                            EXPECT_FALSE(action.newItem.stackId);
                        }
                    }
                    const int32_t requestId = transaction.legacy.legacyRequestId;
                    if (remaining && !instabuild) {
                        const auto& legacy = transaction.legacy.legacyTransactions;
                        EXPECT_LT(requestId, 0)
                            << "a surviving predicted stack records its negative-even legacy ID and exact changed slot";
                        EXPECT_EQ(requestId % 2, 0);
                        ASSERT_TRUE(legacy);
                        EXPECT_EQ(legacy->size(), 1);
                        EXPECT_EQ((*legacy)[0].containerId, (offhand ? 34 : 29));
                        ASSERT_EQ((*legacy)[0].changedSlots.size(), 1);
                        EXPECT_EQ((*legacy)[0].changedSlots[0].slotId, (offhand ? 0 : 4));
                        if (offhand)
                            rig.session.Inventory().ClickSlot(perlin::inventory::kOffhand, false);
                        else
                            rig.session.Inventory().SendDropRequest(4, 1);
                        ASSERT_FALSE(rig.requests.empty())
                            << "the next ordinary inventory request references the surviving legacy-predicted stack";
                        ASSERT_FALSE(rig.requests.back().actions.empty());
                        EXPECT_EQ(rig.requests.back().actions[0].source.stackId, requestId);
                    } else {
                        EXPECT_EQ(requestId, 0)
                            << "an empty resulting stack or unchanged Instabuild use has no legacy changed-slot metadata";
                        EXPECT_FALSE(transaction.legacy.legacyTransactions);
                    }
                    EXPECT_EQ(std::find(rig.packetIds.begin(), rig.packetIds.end(),
                                        proto::ClientStartItemCooldownPacket::kId),
                              rig.packetIds.end())
                        << "local cooldown prediction does not echo a server-only cooldown packet";
                }
            }
        }
    }

    TEST(ItemUsePackets, PearlCooldown) {
        const float eye[3] = {0, 2, 0};
        for (int protocol : {944, 2193, kBedrockProtocol}) {
            Rig rig(protocol);
            rig.Slot(0, 0, Item(13, 4, 41));
            EXPECT_TRUE(rig.session.Actions().SendUseItemInAir(eye, false))
                << "initial pearl use starts prediction";
            const int32_t firstId = rig.transactions.back().legacy.legacyRequestId;
            EXPECT_TRUE(rig.session.Actions().SendUseItemInAir(eye, false))
                << "a cooldown-blocked attempt is still sent but neither consumes nor resets cooldown";
            EXPECT_TRUE(rig.transactions.back().actions.empty());
            EXPECT_EQ(rig.transactions.back().legacy.legacyRequestId, 0);
            EXPECT_EQ(rig.session.Carried().inventory.hotbar[0].count, 3);
            EXPECT_EQ(rig.session.Cooldowns().Ticks("minecraft:ender_pearl"), 20);
            rig.Slot(0, 1, Item(10, 1, 42));
            rig.session.Inventory().SelectHotbarSlot(1);
            rig.session.Actions().SendUseItemInAir(eye, false);
            rig.Inject(proto::ClientStartItemCooldownPacket{"ender_pearl", 0});
            rig.session.Inventory().SelectHotbarSlot(0);
            rig.session.Actions().SendUseItemInAir(eye, false);
            EXPECT_EQ(rig.transactions.back().legacy.legacyRequestId, firstId - 6)
                << "blocked and non-consuming ordinary air calls both advance the process-wide legacy scope counter";
        }
    }

    TEST(ItemUsePackets, LegacyInventoryDecoratesTheStack) {
        const float eye[3] = {0, 2, 0};
        for (int protocol : {944, 2193, kBedrockProtocol}) {
            Rig rig(protocol);
            proto::StartGamePacket start;
            start.runtimeEntityId = 7;
            start.entityId = 71;
            start.serverAuthoritativeInventory = false;
            rig.Inject(start);
            rig.Slot(0, 0, Item(13, 3, 61));
            EXPECT_TRUE(rig.session.Actions().SendUseItemInAir(eye, false))
                << "ordinary legacy-inventory mode still decorates a surviving predicted stack with a legacy request ID";
            ASSERT_FALSE(rig.transactions.empty());
            EXPECT_EQ(rig.transactions.back().actions.size(), 1);
            EXPECT_LT(rig.transactions.back().legacy.legacyRequestId, 0);
            EXPECT_EQ(rig.transactions.back().legacy.legacyRequestId % 2, 0);
        }
    }

    TEST(ItemUsePackets, UpdatesDuringTheSendWin) {
        const float eye[3] = {0, 2, 0};
        for (int correction = 0; correction < 6; ++correction) {
            Rig rig(2193);
            const auto original = Item(13, 3, 51);
            rig.Slot(0, 4, original);
            rig.session.Inventory().SelectHotbarSlot(4);
            rig.duringUseSend = [&] {
                switch (correction) {
                case 0:
                    rig.Slot(0, 4, Item(13, 5, 72));
                    break;
                case 1:
                    rig.Slot(0, 4, original);
                    break;
                case 2:
                    rig.Slot(0, 9, Item(10, 8, 73));
                    break;
                case 3:
                    rig.Inject(proto::ClientStartItemCooldownPacket{"minecraft:ender_pearl", 7});
                    break;
                case 4:
                    rig.Inject(proto::ClientStartItemCooldownPacket{"wind_charge", 7});
                    break;
                case 5:
                    rig.session.BeginReplayMode("new-use-world", 7, 2193);
                    break;
                }
            };
            EXPECT_TRUE(rig.session.Actions().SendUseItemInAir(eye, false))
                << "use can receive an authoritative update during its send callback";
            rig.duringUseSend = {};
            const int expectedCount = correction == 0 ? 5 : correction == 1 || correction == 5 ? 3 : 2;
            const int expectedCooldown = correction == 3 ? 7 : correction == 5 ? 0 : 20;
            EXPECT_EQ(rig.session.Carried().inventory.hotbar[4].count, expectedCount)
                << "server slot/category/reset updates win without unrelated updates discarding valid local prediction";
            EXPECT_EQ(rig.session.Cooldowns().Ticks("minecraft:ender_pearl"), expectedCooldown);
        }
    }

    TEST(ItemUsePackets, FailedSendKeepsTheStack) {
        const float eye[3] = {0, 2, 0};
        Rig rig(2193);
        rig.Slot(0, 0, Item(13, 3, 81));
        MovementProtocolTestAccess::ReplayTransport(rig.session, false);
        EXPECT_FALSE(rig.session.Actions().SendUseItemInAir(eye, false))
            << "a failed send does not commit a throwable decrement or cooldown";
        EXPECT_EQ(rig.session.Carried().inventory.hotbar[0].count, 3);
        EXPECT_EQ(rig.session.Cooldowns().Ticks("minecraft:ender_pearl"), 0);
        MovementProtocolTestAccess::ReplayTransport(rig.session, true);
    }

    TEST(ItemUsePackets, ChargeCompletion) {
        for (int protocol : {944, 2193, kBedrockProtocol}) {
            Rig rig(protocol);
            proto::EntityEventPacket event;
            event.eventId = proto::EntityEventPacketEventId::ChargedItem;
            event.runtimeEntityId = 8;
            rig.Inject(event);
            EXPECT_FALSE(rig.session.Player().TakeChargedItemUseReset())
                << "another actor's charge completion cannot reset local item use";
            event.runtimeEntityId = 7;
            rig.Inject(event);
            EXPECT_TRUE(rig.session.Player().TakeChargedItemUseReset())
                << "local charge completion is a consume-once input reset event";
            EXPECT_FALSE(rig.session.Player().TakeChargedItemUseReset());
            rig.Inject(event);
            rig.session.BeginReplayMode("next-item-session", 0, protocol);
            EXPECT_FALSE(rig.session.Player().TakeChargedItemUseReset())
                << "a new replay session clears an old charge-completion event";
            event.runtimeEntityId = 0;
            rig.Inject(event);
            EXPECT_FALSE(rig.session.Player().TakeChargedItemUseReset())
                << "charge completion before an established local player cannot reset input";
        }
    }

    TEST(ItemUsePackets, TheHeldItemIsDroppedWithATransaction) {
        using Source = proto::TransactionActionsEntrySourceType;
        for (int protocol : {944, 2193, kBedrockProtocol}) {
            Rig rig(protocol);
            rig.Slot(0, 0, Item(10, 3, 27));
            ASSERT_TRUE(rig.session.Actions().DropSelected(1));
            EXPECT_TRUE(rig.requests.empty()) << "a server allows requests only from an open inventory";
            ASSERT_EQ(rig.transactions.size(), 1);
            const proto::Transaction& one = rig.transactions[0];
            EXPECT_EQ(one.transactionType, proto::TransactionTransactionType::Normal);
            ASSERT_EQ(one.actions.size(), 2);
            EXPECT_EQ(one.actions[0].sourceType, Source::WorldInteraction);
            EXPECT_EQ(one.actions[0].oldItem.networkId, 0);
            EXPECT_EQ(one.actions[0].newItem.networkId, 10);
            EXPECT_EQ(one.actions[0].newItem.count, 1);
            EXPECT_EQ(one.actions[1].sourceType, Source::Container);
            EXPECT_EQ(one.actions[1].slot, 0);
            EXPECT_EQ(one.actions[1].oldItem.count, 3);
            EXPECT_EQ(one.actions[1].newItem.count, 2);
            EXPECT_FALSE(one.actions[1].oldItem.stackId);
            EXPECT_LT(one.legacy.legacyRequestId, -1);
            EXPECT_EQ(one.legacy.legacyRequestId % 2, 0);
            ASSERT_TRUE(one.legacy.legacyTransactions);
            EXPECT_EQ(one.legacy.legacyTransactions->size(), 1);
            EXPECT_EQ(rig.session.Carried().inventory.hotbar[0].count, 2);

            rig.session.Inventory().ClickSlot(0, false);
            ASSERT_EQ(rig.requests.size(), 1);
            EXPECT_EQ(rig.requests[0].actions[0].source.stackId, one.legacy.legacyRequestId)
                << "until the server answers, the rest of the stack goes by the drop that changed it";
            rig.AckLatest(proto::ItemStackResponsesEntryStatus::Error);

            ASSERT_TRUE(rig.session.Actions().DropSelected(0));
            ASSERT_EQ(rig.transactions.size(), 2);
            EXPECT_EQ(rig.transactions[1].actions[0].newItem.count, 2) << "the whole stack";
            EXPECT_EQ(rig.transactions[1].actions[1].newItem.networkId, 0);
            EXPECT_EQ(rig.transactions[1].legacy.legacyRequestId, 0);
            EXPECT_TRUE(rig.session.Carried().inventory.hotbar[0].Empty());
            EXPECT_FALSE(rig.session.Actions().DropSelected(1)) << "nothing is left";
            rig.Slot(0, 0, Item(10, 2, 28));
            EXPECT_EQ(rig.session.Carried().inventory.hotbar[0].count, 2) << "the server has the last word";
        }
    }

    TEST(ItemUsePackets, RequestsWaitUntilThePlayerStands) {
        Rig rig(kBedrockProtocol);
        rig.Slot(0, 0, Item(10, 3, 27));
        rig.Slot(0, 1, Item(11, 1, 28));
        auto& inventory = rig.session.Inventory();
        rig.session.Movement().walking = true;
        inventory.SwapSlots(0, 1);
        EXPECT_TRUE(rig.requests.empty());
        EXPECT_TRUE(inventory.NeedsStandstill());
        rig.session.Movement().walking = false;
        inventory.Pump();
        EXPECT_EQ(rig.requests.size(), 1);
        EXPECT_FALSE(inventory.NeedsStandstill()) << "the player walks on while the server answers";
        EXPECT_EQ(rig.session.Carried().inventory.hotbar[1].count, 3);
    }

    TEST(ItemUsePackets, ClosingSendsEverythingAtOnce) {
        Rig rig(kBedrockProtocol);
        proto::ContainerOpenPacket open;
        open.windowId = static_cast<proto::WindowID>(1);
        open.windowType = proto::WindowType::Container;
        rig.Inject(open);
        rig.Slot(0, 0, Item(10, 3, 27));
        rig.Slot(0, 1, Item(11, 1, 28));
        auto& inventory = rig.session.Inventory();
        inventory.SwapSlots(0, 1);
        inventory.SwapSlots(1, 2);
        ASSERT_EQ(rig.requests.size(), 1) << "an open inventory waits for the answer";
        rig.packetIds.clear();
        inventory.Close();
        ASSERT_EQ(rig.requests.size(), 2);
        EXPECT_EQ(rig.requests[1].actions[0].source.stackId, rig.requests[0].requestId)
            << "a swapped stack goes by the request that moved it";
        EXPECT_EQ(rig.packetIds, (std::vector<uint32_t>{proto::ItemStackRequestPacket::kId,
                                                        proto::ContainerClosePacket::kId}));
    }

    TEST(ItemUsePackets, RejectedDropIsNotRetried) {
        for (int protocol : {944, 2193, kBedrockProtocol}) {
            Rig rig(protocol);
            proto::ContainerOpenPacket open;
            open.windowId = static_cast<proto::WindowID>(1);
            open.windowType = proto::WindowType::Horse;
            rig.Inject(open);
            const auto saddle = Item(11, 1, 51);
            rig.Slot(1, 0, saddle, proto::ContainerSlotType::HorseEquip);
            rig.Slot(0, 0, Item(10, 3, 27));
            EXPECT_EQ(rig.session.Carried().inventory.horse[0].count, 1)
                << "horse equipment and held stack are present before drop prediction";
            EXPECT_EQ(rig.session.Carried().inventory.hotbar[0].count, 3);
            EXPECT_TRUE(rig.session.Inventory().SendDropRequest(0, 1))
                << "dropping a nonempty stack in the inventory sends a request";
            rig.AckLatest(proto::ItemStackResponsesEntryStatus::Error);
            ASSERT_EQ(rig.requests.size(), 1)
                << "a rejected drop is not automatically retried against an unknown stack ID";
            EXPECT_EQ(rig.session.Carried().inventory.hotbar[0].count, 3)
                << "rejected drops restore the selected stack and preserve visible horse equipment";
            EXPECT_EQ(rig.session.Carried().inventory.horse[0].count, 1);
            const size_t before = rig.requests.size();
            rig.session.Inventory().ClickSlot(perlin::inventory::kHorse0, false);
            ASSERT_EQ(rig.requests.size(), before + 1)
                << "rejected drops preserve the horse's raw item and stack ID for its next real request";
            ASSERT_FALSE(rig.requests.back().actions.empty());
            EXPECT_EQ(rig.requests.back().actions[0].source.stackId, 51);
            rig.AckLatest();
            rig.session.Inventory().ClickSlot(0, false);
            rig.AckLatest();
            const float eye[3] = {0, 2, 0};
            EXPECT_TRUE(rig.session.Actions().SendUseItemInAir(eye, false))
                << "the restored horse item can be inspected on the use wire path";
            const proto::TransactionUseItem* use =
                rig.transactions.empty()
                    ? nullptr
                    : std::get_if<proto::TransactionUseItem>(&rig.transactions.back().transactionData);
            const auto* extra =
                use ? std::get_if<proto::ItemExtraDataWithoutBlockingTick>(&use->heldItem.extra) : nullptr;
            ASSERT_TRUE(use)
                << "drop rollback preserves unrelated horse NBT through later selection and item use";
            EXPECT_EQ(use->heldItem.networkId, 11);
            EXPECT_EQ(use->heldItem.count, 1);
            ASSERT_TRUE(extra);
            EXPECT_TRUE(extra->nbt);
            EXPECT_EQ(extra->nbt->nbt.bytes,
                      std::get<proto::ItemExtraDataWithoutBlockingTick>(saddle.extra).nbt->nbt.bytes);
        }
    }

    TEST(ItemUsePackets, WindChargesMerge) {
        for (int protocol : {944, 2193, kBedrockProtocol}) {
            Rig rig(protocol);
            rig.Slot(0, 0, Item(12, 40, 71));
            rig.Slot(0, 1, Item(12, 30, 72));
            rig.session.Inventory().ClickSlot(0, false);
            rig.session.Inventory().ClickSlot(1, false);
            ASSERT_EQ(rig.requests.size(), 1) << "dependent inventory click waits for the first response";
            rig.AckLatest();
            const auto view = rig.session.Carried().inventory;
            EXPECT_TRUE(view.hotbar[0].Empty())
                << "wind charges merge to their native stack limit of64 and retain the excess on the cursor";
            EXPECT_EQ(view.hotbar[1].count, 64);
            EXPECT_EQ(view.cursor.count, 6);
            ASSERT_EQ(rig.requests.size(), 2)
                << "wind-charge merge names the moved stack by its request and the untouched one by its ID";
            ASSERT_EQ(rig.requests.back().actions.size(), 1);
            EXPECT_EQ(rig.requests.back().actions[0].count, 34);
            EXPECT_EQ(rig.requests.back().actions[0].source.stackId, rig.requests.front().requestId);
            EXPECT_EQ(rig.requests.back().actions[0].destination.stackId, 72);
            rig.AckLatest();
            rig.Slot(0, 1, Item(12, 32, 99));
            rig.session.Inventory().ClickSlot(1, true);
            EXPECT_EQ(rig.session.Carried().inventory.hotbar[1].count, 33)
                << "a server slot correction supplies the count and stack ID used by the next inventory action";
            EXPECT_EQ(rig.session.Carried().inventory.cursor.count, 5);
            ASSERT_EQ(rig.requests.size(), 3);
            EXPECT_EQ(rig.requests.back().actions[0].destination.stackId, 99);
        }
    }

    TEST(ItemUsePackets, RejectedRequestKeepsCorrections) {
        Rig rig(kBedrockProtocol);
        rig.Slot(0, 0, Item(12, 40, 71));
        rig.Slot(0, 1, Item(12, 30, 72));
        rig.session.Inventory().ClickSlot(0, false);
        rig.session.Inventory().ClickSlot(1, false);
        rig.Slot(0, 1, Item(12, 12, 99));
        rig.Slot(0, 0, Item(12, 8, 100));
        rig.AckLatest(proto::ItemStackResponsesEntryStatus::Error);
        const auto v = rig.session.Carried().inventory;
        EXPECT_EQ(v.hotbar[0].count, 8)
            << "rejected request does not overwrite newer server corrections or send dependent clicks";
        EXPECT_EQ(v.hotbar[1].count, 12);
        EXPECT_TRUE(v.cursor.Empty());
        EXPECT_EQ(rig.requests.size(), 1);
        EXPECT_FALSE(rig.session.Inventory().Busy());
    }

    TEST(ItemUsePackets, ContentsBeforeOpen) {
        Rig rig(kBedrockProtocol);
        rig.Slot(0, 0, Item(12, 8, 71));
        rig.Slot(1, 0, Item(12, 10, 72));
        proto::ContainerOpenPacket open;
        open.windowId = static_cast<proto::WindowID>(1);
        open.windowType = proto::WindowType::Container;
        rig.Inject(open);
        const auto v = rig.session.Carried().inventory;
        EXPECT_EQ(v.hotbar[0].count, 8)
            << "container contents arriving before open do not overwrite the player inventory";
        EXPECT_EQ(v.chest[0].count, 10);
    }

    TEST(ItemUsePackets, HotbarSelection) {
        for (int protocol : {944, 2193, kBedrockProtocol}) {
            // The client builds this descriptor from the held stack without its net ID, like
            // every NetworkItemStackDescriptor made from an ItemStack. Proxies that read the
            // pre-26.40 ID layout reject an ID here and disconnect the player.
            Rig rig(protocol);
            rig.Slot(0, 4, Item(12, 8, 73));
            rig.session.Inventory().SelectHotbarSlot(4);
            EXPECT_FALSE(rig.equipment.empty()) << "selecting a hotbar slot sends the held item change";
            if (!rig.equipment.empty()) {
                const auto& sent = rig.equipment.back();
                EXPECT_EQ(sent.slot, 4) << "the held item change names the selected slot and its stack";
                EXPECT_EQ(sent.selectedSlot, 4);
                EXPECT_EQ(sent.item.networkId, 12);
                EXPECT_EQ(sent.item.count, 8);
                EXPECT_FALSE(sent.item.hasStackId) << "the held item change omits the stack's net ID";
                EXPECT_FALSE(sent.item.stackId);
            }
            const auto held = rig.session.Carried().inventory;
            EXPECT_EQ(held.selected, 4) << "omitting the net ID from the packet keeps the local stack";
            EXPECT_EQ(held.hotbar[4].count, 8);
        }
    }
}
