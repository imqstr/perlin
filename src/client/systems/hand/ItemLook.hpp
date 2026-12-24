#pragma once
#include "client/systems/actor/SpearTiming.hpp"
#include "client/systems/attachable/HeldGrip.hpp"

#include <cstdint>
#include <optional>
#include <string>

namespace perlin::hand {
    enum class ItemKind : uint8_t {
        Plain,
        Food,
        Bow,
        Crossbow,
        Trident,
        Spear,
        Shield,
        Map,
        Spyglass,
        GoatHorn,
        Brush,
        Skull
    };

    struct ItemLook {
        ItemKind kind = ItemKind::Plain;
        bool tool = false; // held upright by its handle
        bool rod = false;  // a tool whose tip points forwards
        bool sword = false;
        HeldGrip grip = HeldGrip::Flat;
        bool low = false;                            // a block that is only a layer
        const bedrock::SpearTiming* spear = nullptr; // none for a spear of a server pack

        // Java 1.8.9 has no way to hold these.
        constexpr bool afterJava189() const {
            switch (kind) {
            case ItemKind::Crossbow:
            case ItemKind::Trident:
            case ItemKind::Spear:
            case ItemKind::Shield:
            case ItemKind::Spyglass:
            case ItemKind::GoatHorn:
            case ItemKind::Brush:
                return true;
            default:
                return false;
            }
        }
    };

    // A server may say itself whether an item is held by its handle.
    ItemLook itemLook(const std::string& name, int aux, std::optional<bool> handEquipped = {});
}
