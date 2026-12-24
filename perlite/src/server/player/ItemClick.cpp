#include "server/player/ItemClick.hpp"

#include "network/session/Session.hpp"
#include "plugin/PluginEvents.hpp"
#include "server/blocks/BlockPlacement.hpp"
#include "server/blocks/BlockUse.hpp"
#include "server/blocks/Buckets.hpp"
#include "server/player/BlockDigging.hpp"
#include "server/player/Equipment.hpp"
#include "server/player/Foods.hpp"
#include "server/player/HeldItemUse.hpp"
#include "server/player/RangedUse.hpp"
#include "server/player/component/LookChanged.hpp"
#include "server/player/component/RaisedShield.hpp"
#include "world/level/block/BlockCatalog.hpp"
#include "world/level/block/Blocks.hpp"

#include <cmath>

namespace perlin::server {
    namespace {
        using Click = proto::TransactionUseItemActionType;

        bool At(Click click) {
            return click == Click::ClickBlock || click == Click::BreakBlock;
        }
    }

    ItemClick::ItemClick(const BlockWorld& blocks, BlockUse& blockUse, BlockPlacement& placement,
                         Buckets& buckets, BlockDigging& digging, Equipment& equipment, HeldItemUse& itemUse,
                         RangedUse& ranged, PluginEvents& events)
        : blocks(blocks), blockUse(blockUse), placement(placement), buckets(buckets), digging(digging),
          equipment(equipment), itemUse(itemUse), ranged(ranged), events(events) {}

    // The client has already shown the click. Give it back what it changed.
    void ItemClick::Correct(Session& who, const proto::TransactionUseItem& use) {
        const auto& at = use.blockPosition;
        const auto within = [](int32_t v, int64_t most) {
            return std::abs(static_cast<int64_t>(v)) <= most;
        };
        if (At(use.actionType) && within(at.x, 30000001) && within(at.z, 30000001) && within(at.y, 100001)) {
            who.CorrectBlock(at.x, at.y, at.z);
            if (use.actionType == Click::ClickBlock && use.face < 6) {
                const BlockPos beside =
                    BlockPos{who.DimensionId(), at.x, at.y, at.z}.Beside(static_cast<int>(use.face));
                who.CorrectBlock(beside.x, beside.y, beside.z);
                who.CorrectBlock(beside.x, beside.y + 1, beside.z);
            }
        }
        who.SendInventory();
    }

    bool ItemClick::Reaches(const Session& who, const proto::TransactionUseItem& use) const {
        const auto& at = use.blockPosition;
        return who.InReach(at.x, at.y, at.z) && blocks.Read({who.DimensionId(), at.x, at.y, at.z}) &&
               (use.actionType != Click::ClickBlock ||
                (use.face < 6 && std::isfinite(use.clickPos.x) && std::isfinite(use.clickPos.y) &&
                 std::isfinite(use.clickPos.z)));
    }

    void ItemClick::Handle(Session& who, const proto::TransactionUseItem& use) {
        const Click click = use.actionType;
        auto& inventory = who.Inventory();
        if (!who.CanAct() || use.hotbarSlot < 0 || use.hotbarSlot >= PlayerInventory::kHotbar)
            return Correct(who, use);
        const bool offhand = use.hand == proto::TransactionUseItemHand::OffHand && click != Click::BreakBlock;
        if (!offhand)
            equipment.SelectHotbar(who, use.hotbarSlot);
        who.NoteActive();
        const HandInUse hand(inventory, offhand);
        if (!inventory.MatchesHeld(use.heldItem) || (At(click) && !Reaches(who, use)))
            return Correct(who, use);
        const auto& at = use.blockPosition;
        if (click == Click::BreakBlock)
            return digging.Finish(who, {who.DimensionId(), at.x, at.y, at.z});
        const bool onBlock = click == Click::ClickBlock;
        if (!onBlock && click != Click::ClickAir)
            return;
        if (events.ItemUse(who, inventory.Held(), offhand, onBlock, at.x, at.y, at.z, use.face))
            return Correct(who, use);
        if (!onBlock)
            InAir(who);
        else if (events.PlayerUse(who, at.x, at.y, at.z, use.face) || !OnBlock(who, use))
            Correct(who, use);
    }

    bool ItemClick::OnBlock(Session& who, const proto::TransactionUseItem& use) {
        const BlockPos at{who.DimensionId(), use.blockPosition.x, use.blockPosition.y, use.blockPosition.z};
        const ItemStack& held = who.Inventory().Held();
        // A sneaking player with something in hand uses the item instead of the block.
        if ((!who.Sneaking() || held.Empty()) && blockUse.Use(who, at)) {
            who.SendHeldSlot();
            return true;
        }
        if (ranged.Throw(who))
            return true;
        const auto& catalog = BlockCatalog::Instance();
        const CatalogItem* item = held.Empty() ? nullptr : catalog.ItemById(held.networkId);
        if (!item)
            return false;
        const bool food = FoodOf(item->name).has_value();
        const bool shield = item->name == "minecraft:shield";
        const bool used = food || shield || RangedUse::Drawn(held) || ArmorSlotFor(held.networkId) >= 0;
        const bool placeable = catalog.PlacementBlockForItem(*item, held.meta) != BlockRegistry::kAir;
        // Food that can be planted is eaten where it cannot.
        if ((placeable || !used) &&
            (placement.Place(who, at, use.face, use.clickPos.y) || (placeable && !food)))
            return true;
        if (shield) {
            RaiseShield(who);
        } else if (food || RangedUse::Drawn(held)) {
            itemUse.Start(who);
            who.SendHeldSlot();
        } else {
            return !placeable && equipment.WearHeldArmor(who);
        }
        return true;
    }

    void ItemClick::InAir(Session& who) {
        if (ranged.Throw(who))
            return;
        const std::string item = ItemNameOf(who.Inventory().Held().networkId);
        if (item == "minecraft:bucket") {
            if (!buckets.Fill(who))
                who.SendHeldSlot();
        } else if (item == "minecraft:shield") {
            RaiseShield(who);
        } else if (!equipment.WearHeldArmor(who)) {
            itemUse.Start(who);
        }
    }

    void ItemClick::RaiseShield(Session& who) {
        who.Put(player::RaisedShield{who.Inventory().offActive});
        who.Put<player::LookChanged>();
    }
}
