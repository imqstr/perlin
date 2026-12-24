#include "client/systems/multiplayer/session/CarriedItems.hpp"

#include <algorithm>
#include <utility>

namespace perlin::session {
    namespace {
        int enchantLevel(const ItemStackInfo& item, int enchant) {
            int highest = 0;
            for (const auto& [id, level] : item.enchants) {
                if (id == enchant) {
                    highest = std::max(highest, level);
                }
            }
            return highest;
        }
    }

    const ItemStackInfo& CarriedItems::Held() const {
        return useOffhand ? inventory.offhand : inventory.hotbar[std::clamp(inventory.selected, 0, 8)];
    }

    bool CarriedItems::ChestOpen() const {
        return inventory.chestOpen || inventory.furnaceKind >= 0;
    }

    bool CarriedItems::ContainerJustOpened() const {
        return window.chestJustOpened || window.workbenchJustOpened;
    }

    int CarriedItems::WaterWalkSpeedEnchant(int depthStrider) const {
        int level = 0;
        for (const auto& item : inventory.armor)
            level = std::max(level, enchantLevel(item, depthStrider));
        return level;
    }

    int CarriedItems::SoulSpeedEnchant() const {
        return enchantLevel(inventory.armor[3], 36);
    }

    int CarriedItems::SwiftSneakEnchant() const {
        return enchantLevel(inventory.armor[2], 37);
    }

    void CarriedItems::SelectSlot(int slot) {
        inventory.selected = std::clamp(slot, 0, inventory::kHotbarCount - 1);
    }

    bool CarriedItems::TakeWorkbenchOpened() {
        return std::exchange(window.workbenchJustOpened, false);
    }

    bool CarriedItems::TakeChestOpened() {
        return std::exchange(window.chestJustOpened, false);
    }
}
