#pragma once
#include "client/systems/multiplayer/InventorySlots.hpp"
#include "client/ui/SceneTarget.hpp"

#include <optional>

namespace perlin::ui {
    // The session's number for a slot. A pack can point at slots that do not exist.
    constexpr std::optional<int> SlotAddress(SlotRef slot) {
        struct Range {
            int first, count;
        };
        const Range range = [&]() -> Range {
            switch (slot.part) {
            case SlotPart::Inventory:
                return {0, inventory::kInventoryCount};
            case SlotPart::Armor:
                return {inventory::kArmor0, 4};
            case SlotPart::Offhand:
                return {inventory::kOffhand, 1};
            case SlotPart::Crafting:
                return {inventory::kCraft0, 4};
            case SlotPart::Output:
                return {inventory::kOutput, 1};
            case SlotPart::Workbench:
                return {inventory::kWork0, 9};
            case SlotPart::Horse:
                return {inventory::kHorse0, inventory::kHorseCount};
            case SlotPart::Container:
                return {inventory::kChest0, inventory::kMaxContainerSlots};
            }
            return {0, 0};
        }();
        if (slot.index < 0 || slot.index >= range.count)
            return std::nullopt;
        return range.first + slot.index;
    }

    constexpr std::optional<SlotRef> SlotOf(const SceneTarget& target) {
        const auto* slot = std::get_if<SlotRef>(&target);
        return slot && SlotAddress(*slot) ? std::optional(*slot) : std::nullopt;
    }
}
