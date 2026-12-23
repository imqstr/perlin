#pragma once
#include "client/systems/model/HudState.hpp"
#include "world/item/Items.hpp"

#include <string_view>

namespace perlin::offhand {
    inline bool Weapon(const ui::HudItem& item) {
        using enum items::ToolKind;
        const auto kind = items::toolKind(item.name);
        return kind == Sword || kind == Axe || kind == Spear || kind == Mace || kind == Trident;
    }

    inline bool MainIdle(std::string_view item, std::string_view target = {}) {
        if (item.empty() || item == "minecraft:air")
            return true;
        const auto& definition = items::find(item);
        if (definition.tool == items::ToolKind::Axe)
            return !(target.ends_with("_log") || target.ends_with("_wood") || target.ends_with("_stem") ||
                     target.ends_with("_hyphae") || target.contains("copper") || target.contains("bamboo"));
        if (definition.tool == items::ToolKind::Shovel || definition.tool == items::ToolKind::Hoe)
            return !(target.contains("dirt") || target.contains("grass") || target.contains("campfire") ||
                     target.contains("podzol") || target.contains("mycelium") || target.contains("rooted"));
        return definition.yieldsToOffhand;
    }

    inline bool MainIdle(const ui::HudItem& main, std::string_view target = {}) {
        return main.Empty() || (main.blockRuntimeId == 0 && MainIdle(main.name, target));
    }

    inline bool UseOffhand(const ui::HudItem& main, const ui::HudItem& off, bool parity,
                           std::string_view target = {}) {
        return parity && !off.Empty() && MainIdle(main, target);
    }

    inline bool AttackOffhand(const ui::HudItem& main, const ui::HudItem& off, bool parity) {
        return parity && main.Empty() && Weapon(off);
    }

    inline const ui::HudItem& UseItem(const ui::HudItem& main, const ui::HudItem& off, bool parity) {
        return UseOffhand(main, off, parity) ? off : main;
    }
}
