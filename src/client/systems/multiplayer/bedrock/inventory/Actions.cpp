#include "client/systems/model/OffhandParity.hpp"
#include "client/systems/multiplayer/GameSession.hpp"
#include "client/systems/multiplayer/ItemNbtInfo.hpp"
#include "world/movement/PerlinStatusEffect.hpp"
#include "client/systems/resources/ServerBlocks.hpp"

#include <algorithm>
#include <iterator>
#include <array>
#include <iostream>
#include "util/Log.hpp"
#include "client/systems/multiplayer/bedrock/inventory/Actions.hpp"

namespace perlin {
    using namespace proto;
    using namespace bedrock::actions;
    using inventory::SameRaw;
    using inventory::SameStack;
    namespace bedrock::actions {
        int StackLimit(const std::string& full) {
            if (full.contains(':') && !full.starts_with("minecraft:")) {
                CustomItemDef item;
                if (ServerBlocks::Instance().Item(full, item) && item.maxStack)
                    return item.maxStack;
            }
            return inventory::VanillaStackLimit(full);
        }

        int ArmorSlotOf(const std::string& full) {
            CustomItemDef custom;
            if (ServerBlocks::Instance().Item(full, custom) && custom.armorSlot >= 0)
                return custom.armorSlot;
            if (full.contains(':') && !full.starts_with("minecraft:"))
                return -1;
            const std::string n = full.starts_with("minecraft:") ? full.substr(10) : full;
            if (n.ends_with("_helmet") || n == "carved_pumpkin" || n.ends_with("_head") ||
                n.ends_with("_skull"))
                return 0;
            if (n.ends_with("_chestplate") || n == "elytra")
                return 1;
            if (n.ends_with("_leggings"))
                return 2;
            if (n.ends_with("_boots"))
                return 3;

            return -1;
        }

        bool OffhandAllowed(const std::string& full, bool parity) {
            return offhand::Allowed(full, parity);
        }

        const std::vector<uint8_t>* NbtOf(const ItemV4& item) {
            if (const auto* with = std::get_if<ItemExtraDataWithBlockingTick>(&item.extra))
                return with->nbt ? &with->nbt->nbt.bytes : nullptr;
            if (const auto* without = std::get_if<ItemExtraDataWithoutBlockingTick>(&item.extra))
                return without->nbt ? &without->nbt->nbt.bytes : nullptr;
            return nullptr;
        }

        bool LockedInSlot(const ItemV4& raw) {
            const auto* nbt = NbtOf(raw);
            return nbt && ParseItemNbt(*nbt).lockedInSlot;
        }

        uint8_t LegacyActionId(ItemStackRequestActionsEntryTypeId id) {
            // Legacy protocols insert PlaceInContainer and TakeOutContainer
            // between Create and LabTableCombine.
            constexpr auto firstShifted = ItemStackRequestActionsEntryTypeId::LabTableCombine;
            const auto value = static_cast<uint32_t>(id);
            return static_cast<uint8_t>(id >= firstShifted ? value + 2 : value);
        }

        int CraftGridAddress(bool workbench, int cell) {
            return (workbench ? inventory::kWork0 : inventory::kCraft0) + cell;
        }

    }

    void bedrock::InventoryState::StackAddress(StackRequestSlotInfo& s, int a, const ItemV4& raw) {
        auto& slots = game.inventory;

        using C = ContainerSlotType;
        C type = C::HotbarAndInventory;
        int slot = a;
        if (a >= inventory::kArmor0 && a < inventory::kOffhand) {
            type = C::Armor;
            slot = a - inventory::kArmor0;
        } else if (a == inventory::kOffhand) {
            type = C::Offhand;
            slot = 1;
        } else if (a >= inventory::kCraft0 && a < inventory::kOutput) {
            type = C::CraftingInput;
            slot = inventory::kPersonalGridSlot + a - inventory::kCraft0;
        } else if (a >= inventory::kWork0 && a < inventory::kPlayerSlots) {
            type = C::CraftingInput;
            slot = inventory::kWorkbenchGridSlot + a - inventory::kWork0;
        } else if (a == inventory::kCursor) {
            type = C::Cursor;
            slot = 0;
        } else if (a >= inventory::kChest0 && a < inventory::kChest0 + 3 && slots.furnaceKind >= 0) {
            const int furnaceSlot = a - inventory::kChest0;
            type = furnaceSlot == 1         ? C::FurnaceFuel
                   : furnaceSlot == 2       ? C::FurnaceOutput
                   : slots.furnaceKind == 1 ? C::BlastFurnaceIngredient
                   : slots.furnaceKind == 2 ? C::SmokerIngredient
                                            : C::FurnaceIngredient;
            slot = furnaceSlot;
        } else if (a >= inventory::kChest0 && a < inventory::kTotal) {
            type = chestSlotType;
            slot = a - inventory::kChest0;
        } else if (a >= inventory::kHorse0 && a < inventory::kChest0) {
            const int horseSlot = a - inventory::kHorse0;
            if (horseSlot < inventory::kHorseEquipmentCount) {
                type = C::HorseEquip;
                slot = horseSlot;
            } else {
                type = C::Container;
                slot = horseSlot - inventory::kHorseEquipmentCount;
            }
        }
        s.slotType.containerId = type;
        s.slotType.dynamicContainerId.reset();
        s.slot = static_cast<uint8_t>(slot);
        s.stackId = raw.stackId.value_or(0);
    }

    bool bedrock::InventoryState::InventoryMover::Move(int src, int dst, int n) {
        if (src == dst)
            return false;
        auto& sourceInfo = items.InfoLocked(src);
        auto& destinationInfo = items.InfoLocked(dst);
        auto& sourceRaw = items.RawLocked(src);
        auto& destinationRaw = items.RawLocked(dst);
        if (sourceInfo.Empty() || sourceRaw.networkId == 0 || sourceRaw.count != sourceInfo.count ||
            destinationRaw.count != destinationInfo.count ||
            (destinationInfo.Empty() != (destinationRaw.networkId == 0)) || LockedInSlot(sourceRaw) ||
            LockedInSlot(destinationRaw) ||
            (!destinationInfo.Empty() && !SameStack(sourceRaw, destinationRaw)))
            return false;
        n = inventory::TransferCount(n, sourceInfo.count, destinationInfo.count,
                                     inventory::SlotCapacity(dst, StackLimit(sourceInfo.name)));
        if (n == 0)
            return false;
        ItemStackRequestActionsEntry action;
        const ItemStackRequestActionsEntryTypeId type = dst == inventory::kCursor
                                                            ? ItemStackRequestActionsEntryTypeId::Take
                                                            : ItemStackRequestActionsEntryTypeId::Place;
        action.typeId = type;
        action.legacyTypeId = LegacyActionId(type);
        action.count = static_cast<uint8_t>(n);
        if (src == inventory::kOutput)
            action.source = inventory::OutputSource(request, items.game.ServerBrand());
        else
            items.StackAddress(action.source, src, sourceRaw);
        items.StackAddress(action.destination, dst, destinationRaw);
        request.actions.push_back(action);
        // Until the server answers, a changed stack goes by the ID of the request that changed it. Some
        // servers give it a new ID at once and refuse the old one in the very next action.
        const auto rename = [&](ItemV4& raw) {
            raw.stackId = request.requestId;
            raw.hasStackId = true;
        };
        const bool renames = !items.legacyInventory;
        if (destinationInfo.Empty()) {
            const bool split = n != sourceInfo.count;
            destinationInfo = sourceInfo;
            destinationRaw = sourceRaw;
            destinationInfo.count = n;
            destinationRaw.count = static_cast<uint16_t>(n);
            if (split || renames)
                rename(destinationRaw);
        } else {
            destinationInfo.count += n;
            destinationRaw.count = static_cast<uint16_t>(destinationRaw.count + n);
            if (renames)
                rename(destinationRaw);
        }
        sourceInfo.count -= n;
        sourceRaw.count = static_cast<uint16_t>(sourceRaw.count - n);
        if (sourceInfo.count <= 0) {
            sourceInfo = GameSession::ItemStackInfo{};
            sourceRaw = ItemV4{};
        } else if (renames) {
            rename(sourceRaw);
        }
        return true;
    }

    bool bedrock::InventoryState::InventoryMover::Swap(int a, int b) {
        if (a == b || items.RawLocked(a).count != items.InfoLocked(a).count ||
            items.RawLocked(b).count != items.InfoLocked(b).count || LockedInSlot(items.RawLocked(a)) ||
            LockedInSlot(items.RawLocked(b)) ||
            items.InfoLocked(a).count > inventory::SlotCapacity(b, StackLimit(items.InfoLocked(a).name)) ||
            items.InfoLocked(b).count > inventory::SlotCapacity(a, StackLimit(items.InfoLocked(b).name)))
            return false;
        ItemStackRequestActionsEntry act;
        act.typeId = ItemStackRequestActionsEntryTypeId::Swap;
        act.legacyTypeId = LegacyActionId(act.typeId);
        items.StackAddress(act.source, a, items.RawLocked(a));
        items.StackAddress(act.destination, b, items.RawLocked(b));
        request.actions.push_back(act);
        std::swap(items.InfoLocked(a), items.InfoLocked(b));
        std::swap(items.RawLocked(a), items.RawLocked(b));
        return true;
    }

    bool bedrock::InventoryState::InventoryMover::QuickMove(int src,
                                                            const std::vector<std::pair<int, int>>& ranges,
                                                            int limit) {
        auto& sourceInfo = items.InfoLocked(src);
        if (sourceInfo.Empty())
            return false;
        const int max = StackLimit(sourceInfo.name);
        const int initial = sourceInfo.count;
        const int target = limit < 0 ? 0 : std::max(0, initial - limit);
        // Fill matching stacks before occupying empty slots, preserving range order.
        for (int pass = 0; pass < 2 && sourceInfo.count > target; pass++)
            for (const auto& [from, to] : ranges)
                for (int d = from; d <= to && sourceInfo.count > target; d++) {
                    if (d == src)
                        continue;
                    auto& destinationInfo = items.InfoLocked(d);
                    if (pass == 0) {
                        if (destinationInfo.Empty() || !SameStack(items.RawLocked(d), items.RawLocked(src)) ||
                            destinationInfo.count >= max)
                            continue;
                        Move(src, d, std::min(sourceInfo.count - target, max - destinationInfo.count));
                    } else if (destinationInfo.Empty()) {
                        Move(src, d, std::min(sourceInfo.count - target, max));
                    }
                }
        return sourceInfo.count < initial;
    }

    void bedrock::InventoryState::InventoryMover::CraftPrelude(GameSession::ItemStackInfo outInfo,
                                                               const ItemV4& outRaw, uint32_t recipeId,
                                                               bool workbench, uint8_t crafts) {
        ItemStackRequestActionsEntry craft;
        craft.typeId = ItemStackRequestActionsEntryTypeId::CraftRecipe;
        craft.legacyTypeId = LegacyActionId(craft.typeId);
        craft.recipeNetworkId = recipeId;
        craft.timesCrafted = crafts;
        request.actions.push_back(craft);
        ItemStackRequestActionsEntry results;
        results.typeId = ItemStackRequestActionsEntryTypeId::ResultsDeprecated;
        results.legacyTypeId = LegacyActionId(results.typeId);
        ItemStackRequestInstanceDescriptor descriptor;
        descriptor.type = ItemStackRequestInstanceDescriptorType::Name;
        descriptor.legacyType = 1;
        descriptor.name = outInfo.name;
        descriptor.metadata = static_cast<int32_t>(outRaw.metadata);
        descriptor.count = static_cast<int16_t>(outInfo.count);
        descriptor.blockRuntimeId = outRaw.blockRuntimeId;
        results.resultItems.push_back(descriptor);
        results.timesCrafted = crafts;
        request.actions.push_back(results);
        for (int i = 0; i < (workbench ? 9 : 4); ++i) {
            const int address = CraftGridAddress(workbench, i);
            if (items.InfoLocked(address).Empty())
                continue;
            ItemStackRequestActionsEntry consume;
            consume.typeId = ItemStackRequestActionsEntryTypeId::Consume;
            consume.legacyTypeId = LegacyActionId(consume.typeId);
            consume.count = crafts;
            items.StackAddress(consume.source, address, items.RawLocked(address));
            request.actions.push_back(consume);
            auto& ingredient = items.InfoLocked(address);
            auto& rawIngredient = items.RawLocked(address);
            ingredient.count -= crafts;
            rawIngredient.count = static_cast<uint16_t>(rawIngredient.count - crafts);
            if (ingredient.count <= 0) {
                ingredient = GameSession::ItemStackInfo{};
                rawIngredient = ItemV4{};
            }
        }
    }

}
