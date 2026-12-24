#include "server/player/Equipment.hpp"

#include "network/session/Session.hpp"
#include "server/player/BlockDigging.hpp"
#include "server/player/PlayerList.hpp"
#include "server/player/component/CrossbowHeld.hpp"
#include "world/inventory/Durability.hpp"

#include <algorithm>
#include <utility>

namespace perlin::server {
    HandInUse::HandInUse(PlayerInventory& inventory, bool offhand)
        : inventory(inventory), before(std::exchange(inventory.offActive, offhand)) {}

    HandInUse::~HandInUse() {
        inventory.offActive = before;
    }

    Equipment::Equipment(const PlayerList& players, BlockDigging& digging)
        : players(players), digging(digging) {}

    void Equipment::LetGo(Session& who) {
        who.StopUsing();
        who.LowerShield();
        who.Drop<player::CrossbowHeld>();
        digging.Stop(who);
    }

    void Equipment::SelectHotbar(Session& who, int slot) {
        auto& inventory = who.Inventory();
        if (slot < 0 || slot >= PlayerInventory::kHotbar || slot == inventory.selected)
            return;
        LetGo(who);
        inventory.selected = slot;
    }

    void Equipment::SwapHands(Session& who) {
        if (!who.CanAct())
            return;
        LetGo(who);
        auto& inventory = who.Inventory();
        std::swap(inventory.main[static_cast<size_t>(inventory.selected)], inventory.offhand);
        who.SendInventory();
        players.ShowArmor(who);
    }

    bool Equipment::WearHeldArmor(Session& who) {
        auto& inventory = who.Inventory();
        ItemStack& held = inventory.HeldRef();
        const int slot = held.Empty() || held.count != 1 ? -1 : ArmorSlotFor(held.networkId);
        if (slot < 0)
            return false;
        ItemStack& worn = inventory.armor[static_cast<size_t>(slot)];
        if (!who.Creative() && worn.Enchant(enchant::Binding) > 0) {
            who.SendInventory();
            return true;
        }
        std::swap(held, worn);
        if (!held.Empty())
            held.stackId = inventory.NewStackId();
        worn.stackId = inventory.NewStackId();
        who.SendHeldSlot();
        who.SendArmorSlot(slot);
        who.SendHeldSelection();
        players.ShowArmor(who);
        return true;
    }

    bool Equipment::Wear(Session& who, ItemStack& item, int amount, bool armor) {
        const int most = item.Empty() ? 0 : MaxDurability(item.networkId);
        const int loss = most > 0 ? durability::Loss(item, std::clamp(amount, 0, most + 1), armor, rng) : 0;
        if (loss == 0)
            return false;
        item.damage = static_cast<uint16_t>(std::min(most, item.damage + loss));
        if (item.damage < most) {
            item.stackId = who.Inventory().NewStackId();
            return true;
        }
        item = {};
        for (Session* s : players.In(who.DimensionId()))
            s->PlaySound("Break", who.X(), who.Y(), who.Z());
        return true;
    }

    void Equipment::DamageHeld(Session& who, int amount) {
        auto& inventory = who.Inventory();
        if (who.Creative() || who.Spectator() || !Wear(who, inventory.HeldRef(), amount, false))
            return;
        if (inventory.offActive)
            return who.SendInventory();
        who.SendSlot(inventory.selected);
        who.SendHeldSelection();
    }

    void Equipment::DamageArmor(Session& who, float hit) {
        if (who.Creative() || who.Spectator())
            return;
        const int amount = std::max(1, static_cast<int>(std::min(hit / 4.0f, 65535.0f)));
        bool changed = false;
        for (int slot = 0; slot < 4; slot++) {
            if (!Wear(who, who.Inventory().armor[static_cast<size_t>(slot)], amount, true))
                continue;
            who.SendArmorSlot(slot);
            changed = true;
        }
        if (changed)
            players.ShowArmor(who);
    }

    void Equipment::DamageShield(Session& who, ItemStack& shield, float hit) {
        if (hit >= 3.0f && !who.Creative() &&
            Wear(who, shield, 1 + static_cast<int>(std::min(hit, 65535.0f)), false))
            who.SendInventory();
    }

    void Equipment::AfterMining(Session& who, float hardness) {
        who.Exhaust(0.005f);
        if (hardness <= 0.0f || who.Creative())
            return;
        const std::string item = ItemNameOf(who.Inventory().Held().networkId);
        if (item.ends_with("_sword") || item.ends_with("trident") || item.ends_with("mace"))
            DamageHeld(who, 2);
        else if (item.ends_with("_pickaxe") || item.ends_with("_axe") || item.ends_with("_shovel") ||
                 item.ends_with("_hoe") || item.ends_with("shears"))
            DamageHeld(who, 1);
    }

    void Equipment::AfterStriking(Session& who) {
        const std::string item = ItemNameOf(who.Inventory().Held().networkId);
        if (item.ends_with("_sword") || item == "minecraft:trident" || item == "minecraft:mace")
            DamageHeld(who, 1);
        else if (item.ends_with("_axe") || item.ends_with("_pickaxe") || item.ends_with("_shovel") ||
                 item.ends_with("_hoe"))
            DamageHeld(who, 2);
    }
}
