#pragma once
#include "client/systems/multiplayer/bedrock/GameSession.hpp"

namespace perlin {
    struct bedrock::InventoryState::InventoryMover {
        InventoryState& items;
        proto::ItemStackRequest& request;
        bool QuickMove(int src, const std::vector<std::pair<int, int>>& ranges, int limit = -1);
        void SetRequestOutput(const session::ItemStackInfo& output, const proto::ItemV4& raw) {
            items.game.Carried().inventory.output = output;
            auto& outputRaw = items.extraRaw[inventory::kOutput - inventory::kInventoryCount];
            outputRaw = raw;
            outputRaw.stackId = request.requestId;
            outputRaw.hasStackId = true;
        }

        void ClearRequestOutput() {
            items.game.Carried().inventory.output = session::ItemStackInfo{};
            items.extraRaw[inventory::kOutput - inventory::kInventoryCount] = proto::ItemV4{};
        }

        void PrepareCreativeOutput(proto::ItemStackRequestActionsEntry& craft, uint32_t entryId,
                                   const session::ItemStackInfo& output, const proto::ItemV4& raw);
        void CraftPrelude(session::ItemStackInfo outInfo, const proto::ItemV4& outRaw, uint32_t recipeId,
                          bool workbench, uint8_t crafts = 1);
        bool Move(int src, int dst, int n);
        bool Swap(int a, int b);
    };

    namespace bedrock::actions {
        // QuickMove visits both endpoints, in the order the caller supplies.
        inline constexpr std::pair kHotbarRange{0, inventory::kHotbarCount - 1};
        inline constexpr std::pair kMainRange{inventory::kHotbarCount, inventory::kInventoryCount - 1};

        inline bool ContainerSlotAvailable(const session::InventoryView& view, int address, bool legacy) {
            if (address >= inventory::kChest0) {
                const bool open = view.chestOpen || view.furnaceKind >= 0;
                const int slot = address - inventory::kChest0;
                return open && slot < view.chestSlots && (legacy || slot < inventory::kStackRequestSlots);
            }
            if (address >= inventory::kHorse0)
                return view.horseOpen &&
                       address - inventory::kHorse0 < inventory::kHorseEquipmentCount + view.horseChestSlots;
            return true;
        }

        int StackLimit(const std::string& full);
        int ArmorSlotOf(const std::string& full);
        bool OffhandAllowed(const std::string& full, bool parity);
        const std::vector<uint8_t>* NbtOf(const proto::ItemV4& item);
        bool LockedInSlot(const proto::ItemV4& raw);
        uint8_t LegacyActionId(proto::ItemStackRequestActionsEntryTypeId id);
        int CraftGridAddress(bool workbench, int cell);
    }

}
