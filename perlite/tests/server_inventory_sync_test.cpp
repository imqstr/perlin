// Everyday play: a placed block is used up and stays used up, a plant goes with the block under it, and a
// wooden door opens and closes by hand.
#include "test_util.hpp"
#include "support/ServerAccess.hpp"

#include "support/LoopbackClient.hpp"

#include "network/session/Session.hpp"
#include "server/player/component/Effects.hpp"
#include "world/level/block/BlockCatalog.hpp"

#include <filesystem>

using namespace perlin::server;
using namespace perlin::server::testaccess;
using perlin::BlockRegistry;
using namespace perlin::server::testclient;

int main() {
    namespace fs = std::filesystem;
    ServerConfig config;
    config.gameMode = 0;
    config.generator = "flat";
    config.loopbackOnly = false;
    config.nethernet = false;
    config.viewDistance = 4;
    config.dataDir = (fs::temp_directory_path() / "perlite_inventory_sync").string();
    config.worldStorage = "none";
    fs::create_directories(config.dataDir);
    Server server(config);
    std::string error;
    CHECK(server.Start(error));
    Client alice(server, "Alice");
    Join(alice);
    proto::SetLocalPlayerAsInitializedPacket init;
    alice.Send(init);
    alice.Settle(10);
    Session* a = server.players.FindByName("Alice");
    CHECK(a != nullptr);
    if (!a)
        return 1;
    const CatalogItem* dirt = BlockCatalog::Instance().ItemByName("minecraft:dirt");
    const CatalogItem* bread = BlockCatalog::Instance().ItemByName("minecraft:bread");
    CHECK(dirt && bread);
    if (!dirt || !bread)
        return 1;
    a->Inventory().main[0] = a->Inventory().MakeStack(dirt->networkId, 5);
    a->Inventory().main[1] = a->Inventory().MakeStack(bread->networkId, 3);
    const int surface = static_cast<int>(std::floor(a->Y() - 1.62)) - 1;

    proto::InventoryTransactionPacket place;
    place.transaction.transactionType = proto::TransactionTransactionType::ItemUse;
    proto::TransactionUseItem use;
    use.actionType = proto::TransactionUseItemActionType::ClickBlock;
    use.triggerType = proto::TransactionUseItemTriggerType::PlayerInput;
    use.blockPosition = {static_cast<int>(a->X()) + 2, surface, static_cast<int>(a->Z())};
    use.face = 1;
    use.hotbarSlot = 0;
    use.heldItem = ToWire(a->Inventory().main[0]);
    const int32_t placementId = a->Inventory().main[0].stackId;
    place.transaction.transactionData = use;
    alice.Take<proto::InventorySlotPacket>();
    alice.Send(place);
    alice.Settle(2);
    std::printf("after place: dirt %d\n", a->Inventory().main[0].count);
    CHECK(a->Inventory().main[0].count == 4);
    CHECK(a->Inventory().main[0].stackId == placementId);
    CHECK(BlockRegistry::Instance().Name(server.dimensions.BlockAt(
              {0, use.blockPosition.x, surface + 1, use.blockPosition.z})) == "minecraft:dirt");
    bool sawAuthoritativeSlot = false;
    for (const auto& slot : alice.Take<proto::InventorySlotPacket>())
        if (slot.windowId == proto::WindowIDVarint::Inventory && slot.slot == 0 && slot.item.count == 4 &&
            slot.item.stackId == placementId)
            sawAuthoritativeSlot = true;
    CHECK(sawAuthoritativeSlot);
    // Same occupied target: reject the prediction without consuming a second block.
    alice.Send(place);
    alice.Settle(2);
    CHECK(a->Inventory().main[0].count == 4 && a->Inventory().main[0].stackId == placementId);
    CHECK(!alice.Take<proto::InventorySlotPacket>().empty());
    // Empty offhand must not fall back to consuming the main-hand block.
    auto emptyOff = use;
    emptyOff.hand = proto::TransactionUseItemHand::OffHand;
    emptyOff.heldItem = {};
    emptyOff.blockPosition.z += 1;
    place.transaction.transactionData = emptyOff;
    alice.Send(place);
    alice.Settle(2);
    CHECK(a->Inventory().main[0].count == 4);
    CHECK(BlockRegistry::Instance().Name(server.dimensions.BlockAt(
              {0, emptyOff.blockPosition.x, surface + 1, emptyOff.blockPosition.z})) == "minecraft:air");
    // Real offhand placement updates the offhand window rather than decrementing the hotbar.
    a->Inventory().offhand = a->Inventory().MakeStack(dirt->networkId, 2);
    emptyOff.heldItem = ToWire(a->Inventory().offhand);
    place.transaction.transactionData = emptyOff;
    alice.Take<proto::InventorySlotPacket>();
    alice.Send(place);
    alice.Settle(2);
    CHECK(a->Inventory().main[0].count == 4 && a->Inventory().offhand.count == 1);
    CHECK(BlockRegistry::Instance().Name(server.dimensions.BlockAt(
              {0, emptyOff.blockPosition.x, surface + 1, emptyOff.blockPosition.z})) == "minecraft:dirt");
    bool sawOffhand = false;
    for (const auto& slot : alice.Take<proto::InventorySlotPacket>())
        if (slot.windowId == proto::WindowIDVarint::Offhand && slot.slot == 0 && slot.item.count == 1)
            sawOffhand = true;
    CHECK(sawOffhand);

    proto::InventoryTransactionPacket eat;
    eat.transaction.transactionType = proto::TransactionTransactionType::ItemUse;
    proto::TransactionUseItem air;
    air.actionType = proto::TransactionUseItemActionType::ClickAir;
    air.triggerType = proto::TransactionUseItemTriggerType::PlayerInput;
    air.hotbarSlot = 1;
    eat.transaction.transactionData = air;
    alice.Send(eat);
    alice.Settle(40);
    proto::InventoryTransactionPacket done;
    done.transaction.transactionType = proto::TransactionTransactionType::ItemRelease;
    proto::TransactionTransactionDataCase2 release;
    release.actionType = proto::TransactionTransactionDataCase2ActionType::Consume;
    release.hotbarSlot = 1;
    done.transaction.transactionData = release;
    alice.Send(done);
    alice.Settle(4);
    std::printf("after eating: dirt %d bread %d\n", a->Inventory().main[0].count,
                a->Inventory().main[1].count);
    CHECK(a->Inventory().main[0].count == 4);
    const auto* potion = BlockCatalog::Instance().ItemByName("minecraft:potion");
    const auto* bottle = BlockCatalog::Instance().ItemByName("minecraft:glass_bottle");
    CHECK(potion && bottle);
    if (potion && bottle) {
        a->SetFood(20, 5);
        a->Inventory().selected = 3;
        auto& offhand = a->Inventory().offhand;
        offhand = a->Inventory().MakeStack(potion->networkId, 1);
        offhand.meta = 14;
        air.hotbarSlot = 0;
        air.hand = proto::TransactionUseItemHand::OffHand;
        air.heldItem = ToWire(offhand);
        eat.transaction.transactionData = air;
        alice.Send(eat);
        alice.Settle(10);
        CHECK(a->Inventory().selected == 3 && offhand.networkId == potion->networkId);
        CHECK(a->EffectLevel(1) == 0);
        alice.Send(eat);
        alice.Settle(30);
        CHECK(a->Inventory().selected == 3 && offhand.networkId == bottle->networkId && offhand.count == 1);
        CHECK(a->EffectLevel(1) == 1 && a->Food() == 20);

        a->SetGameMode(1);
        auto& held = a->Inventory().main[3];
        held = a->Inventory().MakeStack(potion->networkId, 1);
        held.meta = 5;
        air.hotbarSlot = 3;
        air.hand = proto::TransactionUseItemHand::MainHand;
        air.heldItem = ToWire(held);
        eat.transaction.transactionData = air;
        alice.Send(eat);
        alice.Settle(40);
        CHECK(held.networkId == potion->networkId && held.meta == 5 && held.count == 1);
        CHECK(a->EffectLevel(16) == 1);
        a->SetGameMode(0);
    }
    // A plant goes when the block under it does; a door opens by hand using the lower-half state.
    {
        const int gx = static_cast<int>(a->X()) + 4, gz = static_cast<int>(a->Z());
        Put(server, gx, surface + 1, gz, "minecraft:short_grass");
        alice.Settle(2);
        CHECK(BlockRegistry::Instance().Name(server.dimensions.BlockAt({0, gx, surface + 1, gz})) ==
              "minecraft:short_grass");
        Put(server, gx, surface, gz, "minecraft:air");
        alice.Settle(3);
        CHECK(BlockRegistry::Instance().Name(server.dimensions.BlockAt({0, gx, surface + 1, gz})) ==
              "minecraft:air");

        const int dx = static_cast<int>(a->X()) + 1, dz = static_cast<int>(a->Z()) + 2;
        Put(server, dx, surface + 1, dz, "minecraft:air");
        alice.Settle(1);
        const CatalogItem* door = BlockCatalog::Instance().ItemByName("minecraft:wooden_door");
        CHECK(door != nullptr);
        if (door) {
            a->Inventory().main[2] = a->Inventory().MakeStack(door->networkId, 1);
            a->Inventory().selected = 2;
            CHECK(server.placement.Place(*a, {kOverworld, dx, surface, dz}, 1, 1.0));
        }
        alice.Settle(2);
        CHECK(server.blockUse.Use(*a, {kOverworld, dx, surface + 2, dz}));
        alice.Settle(2);
        const auto openBit = [&](int y) {
            for (const auto& [k, v] :
                 BlockRegistry::Instance().States(server.dimensions.BlockAt({0, dx, y, dz})))
                if (k == "open_bit")
                    return std::get<bool>(v);
            return false;
        };
        CHECK(openBit(surface + 1) && !openBit(surface + 2));
        CHECK(BlockRegistry::Instance().Name(server.dimensions.BlockAt({0, dx, surface + 2, dz})) ==
              "minecraft:wooden_door");
        CHECK(server.blockUse.Use(*a, {kOverworld, dx, surface + 1, dz}));
        alice.Settle(2);
        CHECK(!openBit(surface + 1) && !openBit(surface + 2));
    }
    // Ladder placement retains the clicked wall face and consumes one item.
    if (const auto* ladder = BlockCatalog::Instance().ItemByName("minecraft:ladder")) {
        const int wx = static_cast<int>(std::floor(a->X())) + 5;
        const int wy = surface + 1;
        const int wz = static_cast<int>(std::floor(a->Z()));
        CHECK(Put(server, wx, wy, wz, "minecraft:stone"));
        a->Inventory().selected = 3;
        auto& stack = a->Inventory().main[3];
        stack = a->Inventory().MakeStack(ladder->networkId, 5);
        constexpr int offsets[4][2] = {{0, -1}, {0, 1}, {-1, 0}, {1, 0}};
        for (int face = 2; face <= 5; ++face) {
            const auto& offset = offsets[face - 2];
            const int x = wx + offset[0], z = wz + offset[1];
            CHECK(Put(server, x, wy, z, "minecraft:air"));
            CHECK(server.placement.Place(*a, {kOverworld, wx, wy, wz}, face, 0.5));
            const auto placed = server.dimensions.BlockAt({0, x, wy, z});
            CHECK(BlockRegistry::Instance().Name(placed) == "minecraft:ladder");
            bool matchedFace = false;
            for (const auto& [key, state] : BlockRegistry::Instance().States(placed))
                if (key == "facing_direction")
                    if (const auto* value = std::get_if<int32_t>(&state))
                        matchedFace = *value == face;
            CHECK(matchedFace);
        }
        CHECK(stack.count == 1);
        CHECK(!server.placement.Place(*a, {kOverworld, wx, wy, wz}, 1, 1.0));
        CHECK(stack.count == 1);
        CHECK(Put(server, wx, wy, wz, "minecraft:air"));
        alice.Settle(3);
        for (const auto& [dx, dz] : offsets)
            CHECK(BlockRegistry::Instance().Name(server.dimensions.BlockAt({0, wx + dx, wy, wz + dz})) ==
                  "minecraft:air");
    } else
        CHECK(false);
    // MineBlock is the client's durability prediction, not a second mining operation.
    if (const auto* pick = BlockCatalog::Instance().ItemByName("minecraft:iron_pickaxe")) {
        a->Inventory().main[4] = a->Inventory().MakeStack(pick->networkId, 1);
        a->Inventory().main[4].damage = 7;
        const auto toolId = a->Inventory().main[4].stackId;
        proto::ItemStackRequestPacket packet;
        proto::ItemStackRequest request;
        request.requestId = -1001;
        proto::ItemStackRequestActionsEntry mine;
        mine.typeId = proto::ItemStackRequestActionsEntryTypeId::MineBlock;
        mine.legacyTypeId = static_cast<uint8_t>(mine.typeId);
        mine.hotbarSlot = 4;
        mine.predictedDurability = 8;
        mine.networkId = toolId;
        request.actions.push_back(mine);
        packet.requests.push_back(request);
        alice.Take<proto::ItemStackResponsePacket>();
        alice.Send(packet);
        alice.Settle(2);
        CHECK(a->Inventory().main[4].damage == 7 && a->Inventory().main[4].stackId == toolId);
        bool acknowledged = false;
        for (const auto& response : alice.Take<proto::ItemStackResponsePacket>())
            for (const auto& entry : response.responses)
                if (entry.requestId == request.requestId &&
                    entry.status == proto::ItemStackResponsesEntryStatus::Ok && entry.containers)
                    for (const auto& c : *entry.containers)
                        for (const auto& slot : c.slots)
                            if (slot.slot == 4 && slot.itemStackId == toolId &&
                                slot.durabilityCorrection == 7)
                                acknowledged = true;
        CHECK(acknowledged);
    } else
        CHECK(false);
    // An item in the cursor must be returned when the inventory closes.
    a->Inventory().cursor = a->Inventory().MakeStack(dirt->networkId, 3);
    const auto countDirt = [&] {
        int n = 0;
        for (const auto& stack : a->Inventory().main)
            if (stack.networkId == dirt->networkId)
                n += stack.count;
        return n;
    };
    const int beforeClose = countDirt();
    server.windows.Close(*a);
    CHECK(a->Inventory().cursor.Empty() && countDirt() == beforeClose + 3);
    // A lethal hit uses the actual held totem and leaves the player alive.
    if (const auto* totem = BlockCatalog::Instance().ItemByName("minecraft:totem_of_undying")) {
        a->Inventory().offhand = a->Inventory().MakeStack(totem->networkId, 1);
        a->SetHealth(1.0f);
        CHECK(a->Damage(8.0f, Session::DamageCause::Generic, a->X(), a->Z()));
        CHECK(!a->Dead() && a->Health() == 1.0f && a->Inventory().offhand.Empty());
        CHECK(a->EffectLevel(10) == 2 && a->EffectLevel(22) == 2 && a->EffectLevel(12) == 1);
    } else
        CHECK(false);
    // Dying of an effect ends all the effects while they are being counted down.
    a->ClearEffects();
    a->SetFood(5, 0);
    a->SetHealth(1.0f);
    a->AddEffect(1, 0, 200);
    a->AddEffect(20, 0, 61);
    a->AddEffect(5, 0, 200);
    alice.Settle(30);
    CHECK(a->Dead() && a->Get<player::Effects>().active.empty());
    server.Stop();
    if (g_failed)
        return 1;
    std::printf("server_inventory_sync_test: ok\n");
    return 0;
}
