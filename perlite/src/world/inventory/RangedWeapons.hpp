#pragma once
#include "world/inventory/ItemNbt.hpp"
#include "world/level/block/BlockCatalog.hpp"
#include <algorithm>
#include <optional>
#include <string_view>

namespace perlin::server::ranged {
    inline bool IsArrow(const ItemStack& stack) {
        const auto* item = BlockCatalog::Instance().ItemById(stack.networkId);
        return !stack.Empty() && item &&
               (item->name == "minecraft:arrow" || item->name == "minecraft:tipped_arrow");
    }
    inline bool IsRocket(const ItemStack& stack) {
        const auto* item = BlockCatalog::Instance().ItemById(stack.networkId);
        return !stack.Empty() && item &&
               (item->name == "minecraft:firework_rocket" || item->name == "minecraft:fireworks");
    }
    inline bool IsCrossbowAmmo(const ItemStack& stack) {
        return IsArrow(stack) || IsRocket(stack);
    }
    inline ItemStack* Ammo(PlayerInventory& inv, bool crossbow = false) {
        const auto eligible = [crossbow](const ItemStack& s) {
            return IsArrow(s) || (crossbow && IsRocket(s));
        };
        if (!inv.offActive && eligible(inv.offhand))
            return &inv.offhand;
        if (inv.offActive && eligible(inv.MainHeld()))
            return &inv.main[static_cast<size_t>(inv.selected)];
        for (auto& s : inv.main)
            if (eligible(s))
                return &s;
        return nullptr;
    }
    inline int ChargeTicks(const ItemStack& bow) {
        return 25 - 5 * std::clamp(bow.Enchant(35), 0, 3);
    }
    inline int Shots(const ItemStack& bow) {
        return bow.Enchant(33) > 0 ? 3 : 1;
    }
    inline int Piercing(const ItemStack& bow) {
        return Shots(bow) == 1 ? std::clamp(bow.Enchant(34), 0, 4) : 0;
    }
    inline nbt::Value Residual(const ItemStack& item) {
        auto root = nbt::Value::Make(nbt::Compound);
        if (!item.extraNbt.empty()) {
            nbt::Value parsed;
            if (nbt::Read(item.extraNbt, nbt::Encoding::LittleEndian, parsed) && parsed.type == nbt::Compound)
                root = std::move(parsed);
        }
        return root;
    }
    inline std::optional<ItemStack> Loaded(const ItemStack& bow) {
        auto tag = Residual(bow);
        const auto* loaded = tag.Find("chargedItem");
        ItemStack ammo;
        if (!loaded || loaded->type != nbt::Compound || !ItemFromNbt(*loaded, nullptr, ammo) ||
            !IsCrossbowAmmo(ammo))
            return std::nullopt;
        ammo.count = 1;
        return ammo;
    }
    inline void StoreCharge(ItemStack& bow, const ItemStack* ammo) {
        auto tag = Residual(bow);
        std::erase_if(tag.compound, [](const nbt::Value::Entry& e) {
            return e.first == "chargedItem";
        });
        if (ammo && IsCrossbowAmmo(*ammo)) {
            ItemStack one = *ammo;
            one.count = 1;
            tag.Set("chargedItem", ItemToNbt(one, 0));
        }
        bow.extraNbt.clear();
        if (!tag.compound.empty())
            nbt::Write(tag, nbt::Encoding::LittleEndian, bow.extraNbt);
    }
    // One authoritative load; a second attempt cannot consume an additional arrow.
    inline bool Load(PlayerInventory& inv, bool creative) {
        auto& bow = inv.HeldRef();
        const auto* item = BlockCatalog::Instance().ItemById(bow.networkId);
        if (bow.Empty() || !item || item->name != "minecraft:crossbow" || Loaded(bow))
            return false;
        auto* ammo = Ammo(inv, true);
        ItemStack fallback;
        if (!ammo && creative) {
            if (const auto* arrow = BlockCatalog::Instance().ItemByName("minecraft:arrow")) {
                fallback.networkId = arrow->networkId;
                fallback.count = 1;
                ammo = &fallback;
            }
        }
        if (!ammo)
            return false;
        StoreCharge(bow, ammo);
        if (!creative && --ammo->count == 0)
            *ammo = {};
        bow.stackId = inv.NewStackId();
        return true;
    }
}
