#include "util/Env.hpp"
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
    using inventory::SameStack;

    namespace {
        constexpr int kFurnaceInput = inventory::kChest0;
        constexpr int kFurnaceFuel = inventory::kChest0 + 1;
        constexpr int kFurnaceOutput = inventory::kChest0 + 2;
        constexpr int kHorseStorage = inventory::kHorse0 + inventory::kHorseEquipmentCount;
        constexpr int kMaxCraftsPerRequest = 64;
        constexpr int kSpreadOnePerSlot = 1;
    }

    void bedrock::InventoryState::ClickSlot(int addr, bool right) {
        if (addr < 0 || addr >= inventory::kTotal || addr == inventory::kCursor)
            return;
        Enqueue([this, addr, right](ItemStackRequest& request) {
            if (!ContainerSlotAvailable(game.inventory, addr, legacyInventory))
                return false;
            InventoryMover mover{*this, request};
            auto& slotItem = InfoLocked(addr);
            auto& cursor = InfoLocked(inventory::kCursor);
            const ItemV4& slotRaw = RawLocked(addr);
            const ItemV4& cursorRaw = RawLocked(inventory::kCursor);
            if (addr == inventory::kOutput) {
                if (slotItem.Empty() || craftedRecipe < 0 ||
                    craftedRecipe >= static_cast<int>(recipes.size()))
                    return false;
                if (!cursor.Empty() && (!SameStack(cursorRaw, slotRaw) ||
                                        cursor.count + slotItem.count > StackLimit(cursor.name)))
                    return false;
                const session::ItemStackInfo outInfo = slotItem;
                const ItemV4 outRaw = slotRaw;
                mover.CraftPrelude(outInfo, outRaw, recipes[static_cast<size_t>(craftedRecipe)].netId,
                                   game.inventoryWindow.workbenchOpen);
                mover.SetRequestOutput(outInfo, outRaw);
                const bool moved = mover.Move(inventory::kOutput, inventory::kCursor, outInfo.count);
                RecomputeOutputLocked();
                return moved;
            }
            const bool cursorEmpty = cursor.Empty(), slotEmpty = slotItem.Empty();
            if (game.inventory.furnaceKind >= 0 && addr == kFurnaceOutput && !cursorEmpty &&
                (slotEmpty || !SameStack(slotRaw, cursorRaw)))
                return false;
            if (!cursorEmpty) {
                if (addr >= inventory::kArmor0 && addr < inventory::kOffhand &&
                    ArmorSlotOf(cursor.name) != addr - inventory::kArmor0)
                    return false;
                if (addr == inventory::kOffhand && !OffhandAllowed(cursor.name, game.BedrockOffhandParity()))
                    return false;
                if (addr == inventory::kHorse0 && !cursor.name.contains("saddle"))
                    return false;
                if (addr == inventory::kHorse0 + 1 && !cursor.name.contains("horse_armor") &&
                    !cursor.name.contains("carpet"))
                    return false;
            }
            const int stackLimit = cursorEmpty ? 64 : StackLimit(cursor.name);
            if (cursorEmpty) {
                if (slotEmpty)
                    return false;
                const int pickup = right ? (slotItem.count + 1) / 2 : slotItem.count;
                mover.Move(addr, inventory::kCursor, pickup);
            } else if (slotEmpty) {
                mover.Move(inventory::kCursor, addr, right ? 1 : cursor.count);
            } else if (!SameStack(slotRaw, cursorRaw)) {
                mover.Swap(inventory::kCursor, addr);
            } else if (right) {
                if (slotItem.count >= stackLimit)
                    return false;
                mover.Move(inventory::kCursor, addr, 1);
            } else {
                const int count = std::min(cursor.count, stackLimit - slotItem.count);
                if (count <= 0)
                    return false;
                mover.Move(inventory::kCursor, addr, count);
            }
            if (game.IsCraftAddr(addr))
                RecomputeOutputLocked();
            return !request.actions.empty();
        });
    }

    void bedrock::InventoryState::ShiftClick(int addr) {
        if (addr < 0 || addr >= inventory::kTotal || addr == inventory::kCursor)
            return;
        Enqueue([this, addr](ItemStackRequest& request) {
            auto& slots = game.inventory;

            if (!ContainerSlotAvailable(game.inventory, addr, legacyInventory))
                return false;
            InventoryMover mover{*this, request};
            auto& slotItem = InfoLocked(addr);
            if (slotItem.Empty())
                return false;
            const std::vector<std::pair<int, int>> mainThenHotbar = {kMainRange, kHotbarRange};
            bool ok = false;
            if (addr == inventory::kOutput) {
                if (craftedRecipe < 0 || craftedRecipe >= static_cast<int>(recipes.size()))
                    return false;
                session::ItemStackInfo outInfo = slotItem;
                ItemV4 outRaw = RawLocked(addr);
                int room = 0;
                for (int d = 0; d < inventory::kInventoryCount; ++d) {
                    const auto& dst = InfoLocked(d);
                    const auto& raw = RawLocked(d);
                    if (raw.count == dst.count && dst.Empty() == (raw.networkId == 0) && !LockedInSlot(raw) &&
                        (dst.Empty() || SameStack(raw, outRaw)))
                        room += std::max(0, StackLimit(outInfo.name) - dst.count);
                }
                // Perlite accepts up to 64 recipe executions in one request. A
                // normal crafting-grid stack also holds at most 64 ingredients.
                int crafts = std::min(kMaxCraftsPerRequest, room / outInfo.count);
                for (int i = 0; i < (game.inventoryWindow.workbenchOpen ? 9 : 4); ++i) {
                    const int input = CraftGridAddress(game.inventoryWindow.workbenchOpen, i);
                    const auto& stack = InfoLocked(input);
                    if (!stack.Empty()) {
                        const auto& raw = RawLocked(input);
                        if (raw.networkId == 0 || raw.count != stack.count || LockedInSlot(raw))
                            return false;
                        crafts = std::min(crafts, stack.count);
                    }
                }
                if (crafts == 0)
                    return false;
                mover.CraftPrelude(outInfo, outRaw, recipes[static_cast<size_t>(craftedRecipe)].netId,
                                   game.inventoryWindow.workbenchOpen, static_cast<uint8_t>(crafts));
                outInfo.count *= crafts;
                outRaw.count = static_cast<uint16_t>(outInfo.count);
                mover.SetRequestOutput(outInfo, outRaw);
                ok = mover.QuickMove(inventory::kOutput, {kHotbarRange, kMainRange}) && slots.output.Empty();
                mover.ClearRequestOutput();
                RecomputeOutputLocked();
                return ok;
            }
            if (addr >= inventory::kChest0) {
                ok = mover.QuickMove(addr, {kHotbarRange, kMainRange});
            } else if (addr < inventory::kInventoryCount && slots.furnaceKind >= 0) {
                constexpr std::string_view kNamespace = "minecraft:";
                const std::string itemName = slotItem.name.starts_with(kNamespace)
                                                 ? slotItem.name.substr(kNamespace.size())
                                                 : slotItem.name;
                const bool fuel = itemName == "coal" || itemName == "charcoal" || itemName == "coal_block" ||
                                  itemName == "lava_bucket" || itemName == "blaze_rod" ||
                                  itemName == "stick" || itemName.ends_with("_planks") ||
                                  itemName.contains("_log") || itemName == "dried_kelp_block" ||
                                  itemName == "bamboo";
                const int target = fuel ? kFurnaceFuel : kFurnaceInput;
                ok = mover.QuickMove(addr, {{target, target}});
            } else if (addr < inventory::kInventoryCount && slots.chestOpen && slots.chestSlots > 0) {
                const int count = legacyInventory ? slots.chestSlots
                                                  : std::min(slots.chestSlots, inventory::kStackRequestSlots);
                ok = mover.QuickMove(addr, {{inventory::kChest0, inventory::kChest0 + count - 1}});
            } else if (addr >= inventory::kHorse0) {
                ok = mover.QuickMove(addr, mainThenHotbar);
            } else if (addr < inventory::kInventoryCount && slots.horseOpen &&
                       ((slotItem.name.contains("saddle") && slots.horse[0].Empty()) ||
                        ((slotItem.name.contains("horse_armor") || slotItem.name.contains("carpet")) &&
                         slots.horse[1].Empty()))) {
                const int target =
                    slotItem.name.contains("saddle") ? inventory::kHorse0 : inventory::kHorse0 + 1;
                ok = mover.QuickMove(addr, {{target, target}});
            } else if (addr < inventory::kInventoryCount && slots.horseOpen && slots.horseChestSlots > 0) {
                ok = mover.QuickMove(addr, {{kHorseStorage, kHorseStorage - 1 + slots.horseChestSlots}});
            } else if (addr < inventory::kInventoryCount) {
                const int slot = ArmorSlotOf(slotItem.name);
                if (slot >= 0 && InfoLocked(inventory::kArmor0 + slot).Empty())
                    ok = mover.QuickMove(addr, {{inventory::kArmor0 + slot, inventory::kArmor0 + slot}});
                if (!ok)
                    ok = mover.QuickMove(addr, addr < inventory::kHotbarCount
                                                   ? std::vector<std::pair<int, int>>{kMainRange}
                                                   : std::vector<std::pair<int, int>>{kHotbarRange});
            } else {
                ok = mover.QuickMove(addr, mainThenHotbar);
            }
            if (game.IsCraftAddr(addr))
                RecomputeOutputLocked();
            return ok;
        });
    }

    void bedrock::InventoryState::AutoPlaceOne(int addr) {
        if (addr < inventory::kChest0 || addr >= inventory::kTotal)
            return;
        Enqueue([this, addr](ItemStackRequest& request) {
            if (!ContainerSlotAvailable(game.inventory, addr, legacyInventory))
                return false;
            InventoryMover mover{*this, request};
            return mover.QuickMove(addr, {kHotbarRange, kMainRange}, 1);
        });
    }

    bool bedrock::InventoryState::SelectHotbarSlot(int slot) {
        if (slot < 0 || slot >= inventory::kHotbarCount)
            return false;
        MobEquipmentPacket packet;
        {
            std::lock_guard lock(game.statusMutex);
            game.inventory.selected = slot;
            packet.item = inventoryRaw[slot];
        }
        // The client builds this descriptor from the held stack without its net ID.
        packet.item.hasStackId = false;
        packet.item.stackId.reset();
        packet.runtimeEntityId = game.motionState.runtimeId;
        packet.slot = static_cast<uint8_t>(slot);
        packet.selectedSlot = packet.slot;
        packet.windowId = WindowID::Inventory;
        return game.Send(packet);
    }

    void bedrock::InventoryState::HotbarKey(int addr, int hotbar) {
        if (addr < 0 || addr >= inventory::kTotal || addr == inventory::kCursor || hotbar < 0 ||
            hotbar >= inventory::kHotbarCount || addr == hotbar)
            return;
        Enqueue([this, addr, hotbar](ItemStackRequest& request) {
            if (!ContainerSlotAvailable(game.inventory, addr, legacyInventory))
                return false;
            InventoryMover mover{*this, request};
            const session::ItemStackInfo addressItem = InfoLocked(addr), hotbarItem = InfoLocked(hotbar);
            const bool addrEmpty = addressItem.Empty(), hotbarEmpty = hotbarItem.Empty();
            if (addrEmpty && hotbarEmpty)
                return false;
            if (addr == inventory::kOutput) {
                if (addrEmpty || craftedRecipe < 0 || craftedRecipe >= static_cast<int>(recipes.size()))
                    return false;
                if ((!hotbarEmpty && !SameStack(RawLocked(hotbar), RawLocked(inventory::kOutput))) ||
                    hotbarItem.count + addressItem.count > StackLimit(addressItem.name) ||
                    LockedInSlot(RawLocked(hotbar)))
                    return false;
                const session::ItemStackInfo outInfo = addressItem;
                ItemV4 outRaw = RawLocked(addr);
                mover.CraftPrelude(outInfo, outRaw, recipes[static_cast<size_t>(craftedRecipe)].netId,
                                   game.inventoryWindow.workbenchOpen);
                mover.SetRequestOutput(outInfo, outRaw);
                const bool ok = mover.QuickMove(inventory::kOutput, {{hotbar, hotbar}});
                mover.ClearRequestOutput();
                RecomputeOutputLocked();
                return ok;
            }
            const auto fits = [&](const session::ItemStackInfo& item) {
                if (item.Empty())
                    return true;
                if (addr >= inventory::kArmor0 && addr < inventory::kOffhand)
                    return ArmorSlotOf(item.name) == addr - inventory::kArmor0;
                if (addr == inventory::kOffhand)
                    return OffhandAllowed(item.name, game.BedrockOffhandParity());
                if (addr == inventory::kHorse0)
                    return item.name.contains("saddle");
                if (addr == inventory::kHorse0 + 1)
                    return item.name.contains("horse_armor") || item.name.contains("carpet");
                if (game.inventory.furnaceKind >= 0 && addr == kFurnaceOutput)
                    return false;
                return true;
            };
            if (!fits(hotbarItem))
                return false;
            if (hotbarEmpty)
                mover.Move(addr, hotbar, addressItem.count);
            else if (addrEmpty)
                mover.Move(hotbar, addr, hotbarItem.count);
            else
                mover.Swap(hotbar, addr);
            if (game.IsCraftAddr(addr))
                RecomputeOutputLocked();
            return true;
        });
    }

    void bedrock::InventoryState::SwapOffhand(int addr) {
        if (addr < 0 || addr >= inventory::kTotal || addr == inventory::kOffhand ||
            addr == inventory::kCursor || addr == inventory::kOutput)
            return;
        Enqueue([this, addr](ItemStackRequest& request) {
            if (!ContainerSlotAvailable(game.inventory, addr, legacyInventory))
                return false;
            InventoryMover mover{*this, request};
            const auto& slotItem = InfoLocked(addr);
            const auto& offhandItem = InfoLocked(inventory::kOffhand);
            if (slotItem.Empty() && offhandItem.Empty())
                return false;
            if (!slotItem.Empty() && !OffhandAllowed(slotItem.name, game.BedrockOffhandParity()))
                return false;
            if (!offhandItem.Empty() && addr >= inventory::kArmor0 && addr < inventory::kOffhand &&
                ArmorSlotOf(offhandItem.name) != addr - inventory::kArmor0)
                return false;
            if (!offhandItem.Empty() &&
                ((addr == inventory::kHorse0 && !offhandItem.name.contains("saddle")) ||
                 (addr == inventory::kHorse0 + 1 && !offhandItem.name.contains("horse_armor") &&
                  !offhandItem.name.contains("carpet")) ||
                 (game.inventory.furnaceKind >= 0 && addr == kFurnaceOutput)))
                return false;
            if (!mover.Swap(addr, inventory::kOffhand))
                return false;
            if (game.IsCraftAddr(addr))
                RecomputeOutputLocked();
            return true;
        });
    }

    void bedrock::InventoryState::SwapOffhand() {
        int slot = 0;
        {
            std::lock_guard lock(game.statusMutex);
            slot = std::clamp(game.inventory.selected, 0, inventory::kHotbarCount - 1);
        }
        SwapOffhand(slot);
    }

    void bedrock::InventoryState::Spread(const std::vector<int>& slots, int mode) {
        if (slots.empty())
            return;
        Enqueue([this, slots, mode](ItemStackRequest& request) {
            InventoryMover mover{*this, request};
            auto& cursor = InfoLocked(inventory::kCursor);
            if (cursor.Empty())
                return false;
            const ItemV4 cursorRaw = RawLocked(inventory::kCursor);
            const int max = StackLimit(cursor.name);
            std::vector<int> valid;
            for (int address : slots) {
                if (address < 0 || (address >= inventory::kPlayerSlots && address < inventory::kChest0) ||
                    address >= inventory::kTotal || address == inventory::kCursor ||
                    address == inventory::kOutput ||
                    !ContainerSlotAvailable(game.inventory, address, legacyInventory))
                    continue;
                if (address >= inventory::kArmor0 && address < inventory::kOffhand &&
                    ArmorSlotOf(cursor.name) != address - inventory::kArmor0)
                    continue;
                if (address == inventory::kOffhand &&
                    !OffhandAllowed(cursor.name, game.BedrockOffhandParity()))
                    continue;
                const session::ItemStackInfo& slotItem = InfoLocked(address);
                if (!slotItem.Empty() && !SameStack(RawLocked(address), cursorRaw))
                    continue;
                if (address >= inventory::kChest0 &&
                    (!(game.inventory.chestOpen || game.inventory.furnaceKind >= 0) ||
                     address - inventory::kChest0 >= game.inventory.chestSlots ||
                     (game.inventory.furnaceKind >= 0 && address == kFurnaceOutput)))
                    continue;
                if (std::ranges::find(valid, address) == valid.end())
                    valid.push_back(address);
            }
            if (valid.empty())
                return false;
            const int total = cursor.count;
            const int each =
                mode == kSpreadOnePerSlot ? 1 : std::max(1, total / static_cast<int>(valid.size()));
            for (int address : valid) {
                if (InfoLocked(inventory::kCursor).Empty())
                    break;
                const int room = max - InfoLocked(address).count;
                const int count = std::min({each, room, InfoLocked(inventory::kCursor).count});
                if (count <= 0)
                    continue;
                mover.Move(inventory::kCursor, address, count);
            }
            for (int address : valid)
                if (game.IsCraftAddr(address)) {
                    RecomputeOutputLocked();
                    break;
                }
            return !request.actions.empty();
        });
    }

}
