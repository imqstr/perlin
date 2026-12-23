#pragma once
#include "client/systems/model/Equipment.hpp"
#include "client/systems/model/GameMode.hpp"
#include "client/systems/multiplayer/GameSession.hpp"

#include <algorithm>
#include <string>
#include <string_view>

namespace perlin::detail {
    inline bool IsAmmoFor(std::string_view weapon, std::string_view item) {
        if (item == "minecraft:arrow" || item == "minecraft:spectral_arrow" ||
            item == "minecraft:tipped_arrow")
            return true;
        return weapon == "minecraft:crossbow" && item == "minecraft:firework_rocket";
    }

    inline bool HasAmmo(const Equipment& equipment, GameSession* live, const std::string& weapon) {
        if (weapon != "minecraft:bow" && weapon != "minecraft:crossbow")
            return true;
        if (live) {
            const auto mode = static_cast<session::GameMode>(live->GameType());
            if (mode == session::GameMode::Creative || session::spectatorMode(mode))
                return true;
        }
        if (weapon == "minecraft:crossbow" && live && live->HeldItemIsChargedCrossbow())
            return true;
        const auto ammo = [&](const auto& stack) {
            return !stack.Empty() && IsAmmoFor(weapon, stack.name);
        };
        if (!live)
            return ammo(equipment.offhand) || std::ranges::any_of(equipment.hotbar, ammo);
        const auto inv = live->GetInventory();
        return ammo(inv.offhand) || std::ranges::any_of(inv.hotbar, ammo) ||
               std::ranges::any_of(inv.main, ammo);
    }
}
