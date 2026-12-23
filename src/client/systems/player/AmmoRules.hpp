#pragma once
#include "client/systems/model/Equipment.hpp"
#include "client/systems/model/GameMode.hpp"
#include "client/systems/multiplayer/GameSession.hpp"
#include "world/item/Items.hpp"

#include <algorithm>
#include <string_view>

namespace perlin::detail {
    inline bool HasAmmo(const Equipment& equipment, GameSession* live, std::string_view weapon) {
        const auto& definition = items::find(weapon);
        if (definition.shoots == items::Ammunition::None)
            return true;
        if (live) {
            const auto mode = static_cast<session::GameMode>(live->GameType());
            if (mode == session::GameMode::Creative || session::spectatorMode(mode))
                return true;
        }
        if (definition.useKind == items::UseKind::Crossbow && live && live->HeldItemIsChargedCrossbow())
            return true;
        const auto ammo = [&](const auto& stack) {
            return !stack.Empty() && items::isAmmoFor(definition, items::find(stack.name));
        };
        if (!live)
            return ammo(equipment.offhand) || std::ranges::any_of(equipment.hotbar, ammo);
        const auto inv = live->GetInventory();
        return ammo(inv.offhand) || std::ranges::any_of(inv.hotbar, ammo) ||
               std::ranges::any_of(inv.main, ammo);
    }
}
