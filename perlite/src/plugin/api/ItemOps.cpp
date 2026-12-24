#include "plugin/api/Ops.hpp"

#include "util/Log.hpp"
#include "network/session/Session.hpp"
#include "server/level/Dimensions.hpp"
#include "server/level/DroppedItems.hpp"
#include "server/player/PlayerList.hpp"
#include "world/level/block/BlockCatalog.hpp"
#include "world/loot/Loot.hpp"

namespace perlin::server::api {
    using abi::Op;

    void AddItemOps(Ops& ops, const PlayerList& players, const Dimensions& dimensions, DroppedItems& items) {
        ops.Handle<Op::GiveItem>(
            [&](PluginCall&, const abi::GiveItemRequest& r) -> Result<abi::GiveItemResult> {
                if (r.count == 0 || r.count > 4096)
                    return Fail(Status::BadArguments);
                Session* s = players.InWorld(r.player);
                if (!s)
                    return Fail(Status::NotFound);
                const CatalogItem* item = BlockCatalog::Instance().ItemByName(FullName(r.item));
                if (!item)
                    return Fail(Status::BadArguments);
                const int left = s->Inventory().Give(item->networkId, static_cast<int>(r.count));
                s->SendInventory();
                return abi::GiveItemResult{static_cast<uint32_t>(left)};
            });
        ops.Handle<Op::PlayerInventory>(
            [&](PluginCall&, const abi::PlayerInventoryRequest& r) -> Result<abi::ServerInventory> {
                Session* s = players.InWorld(r.player);
                if (!s)
                    return Fail(Status::NotFound);
                abi::ServerInventory out;
                const PlayerInventory& inv = s->Inventory();
                for (const ItemStack& i : inv.main)
                    out.main.push_back(ItemOf(i));
                for (const ItemStack& i : inv.armor)
                    out.armor.push_back(ItemOf(i));
                out.offhand = ItemOf(inv.offhand);
                out.selected = inv.selected;
                return out;
            });
        ops.Handle<Op::PlayerSetSlot>([&](PluginCall&, const abi::PlayerSetSlotRequest& r) -> Result<void> {
            Session* s = players.InWorld(r.player);
            if (!s)
                return Fail(Status::NotFound);
            const auto stack = StackOf(r.item);
            if (!stack)
                return Fail(Status::BadArguments);
            PlayerInventory& inv = s->Inventory();
            ItemStack* slot = nullptr;
            if (r.container == 0 && r.slot >= 0 && r.slot < PlayerInventory::kMainSlots)
                slot = &inv.main[static_cast<size_t>(r.slot)];
            else if (r.container == 1 && r.slot >= 0 && r.slot < 4)
                slot = &inv.armor[static_cast<size_t>(r.slot)];
            else if (r.container == 2)
                slot = &inv.offhand;
            if (!slot)
                return Fail(Status::BadArguments);
            *slot = *stack;
            if (!slot->Empty())
                slot->stackId = inv.NewStackId();
            s->SendInventory();
            if (r.container != 0)
                players.ShowArmor(*s);
            return {};
        });
        ops.Handle<Op::PlayerClearInventory>(
            [&](PluginCall&, const abi::PlayerClearInventoryRequest& r) -> Result<void> {
                Session* s = players.InWorld(r.player);
                if (!s)
                    return Fail(Status::NotFound);
                PlayerInventory& inv = s->Inventory();
                inv.main.fill({});
                inv.armor.fill({});
                inv.offhand = {};
                inv.cursor = {};
                s->SendInventory();
                players.ShowArmor(*s);
                return {};
            });
        ops.Handle<Op::DropItem>([&](PluginCall&, const abi::DropItemRequest& r) -> Result<void> {
            if (!dimensions.Valid(static_cast<int>(r.dimension)))
                return Fail(Status::BadArguments);
            const auto stack = StackOf(r.item);
            if (!stack || stack->Empty())
                return Fail(Status::BadArguments);
            items.Spawn(*stack, {static_cast<int>(r.dimension), r.x, r.y, r.z, 0, 0.2, 0});
            return {};
        });
        ops.Handle<Op::LootTableOverride>(
            [&](PluginCall& c, const abi::LootTableOverrideRequest& r) -> Result<void> {
                std::string error;
                if (!LootTables::Instance().Override(r.key, r.json, error)) {
                    LogWarn("perlite", "[{}] loot table {}: {}", c.plugin, r.key, error);
                    return Fail(Status::BadArguments);
                }
                return {};
            });
        ops.Handle<Op::LootTableGet>(
            [&](PluginCall&, const abi::LootTableGetRequest& r) -> Result<abi::RestText> {
                std::string text = LootTables::Instance().Source(r.key);
                if (text.empty())
                    return Fail(Status::NotFound);
                return abi::RestText{std::move(text)};
            });
    }
}
