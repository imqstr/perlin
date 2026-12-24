#pragma once
#include "client/systems/sprites/ItemData.hpp"

#include <algorithm>
#include <array>
#include <cstdint>
#include <string>
#include <string_view>
#include <utility>

namespace perlin::entity {
    // How the arms move while an item is used.
    enum class HeldUse : uint8_t {
        None,
        Food,
        Sword,
        Shield,
        Bow,
        Crossbow,
        Trident,
        Spear,
        Spyglass,
        Horn,
        Brush
    };

    inline bool EmptyHand(std::string_view item) {
        return item.empty() || item == "minecraft:air";
    }

    inline HeldUse HeldUseOf(const std::string& item) {
        static constexpr std::array uses{
            std::pair{std::string_view("minecraft:shield"), HeldUse::Shield},
            std::pair{std::string_view("minecraft:bow"), HeldUse::Bow},
            std::pair{std::string_view("minecraft:crossbow"), HeldUse::Crossbow},
            std::pair{std::string_view("minecraft:trident"), HeldUse::Trident},
            std::pair{std::string_view("minecraft:spyglass"), HeldUse::Spyglass},
            std::pair{std::string_view("minecraft:goat_horn"), HeldUse::Horn},
            std::pair{std::string_view("minecraft:brush"), HeldUse::Brush},
        };
        if (EmptyHand(item)) {
            return HeldUse::None;
        }
        if (const auto found =
                std::ranges::find(uses, std::string_view(item), &std::pair<std::string_view, HeldUse>::first);
            found != uses.end()) {
            return found->second;
        }
        if (item.ends_with("_spear")) {
            return HeldUse::Spear;
        }
        if (item.ends_with("_sword")) {
            return HeldUse::Sword;
        }
        return ui::IsFood(item) ? HeldUse::Food : HeldUse::None;
    }
}
