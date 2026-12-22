#pragma once
#include "util/Strings.hpp"

#include <optional>
#include <span>
#include <string>
#include <string_view>

namespace perlin::interaction {
    constexpr bool RepeatsAirUse(std::string_view item) {
        return item == "minecraft:ender_pearl" || item == "minecraft:wind_charge" ||
               item == "minecraft:snowball" || item == "minecraft:egg" || item == "minecraft:blue_egg" ||
               item == "minecraft:brown_egg" || item == "minecraft:ender_eye" ||
               item == "minecraft:experience_bottle" || item == "minecraft:splash_potion" ||
               item == "minecraft:lingering_potion" || item == "minecraft:trident";
    }

    inline bool ListsDestroyableBlock(std::span<const std::string> canDestroy, std::string_view blockName) {
        const auto block = str::StripNamespace(blockName);
        for (const auto& entry : canDestroy)
            if (str::StripNamespace(entry) == block)
                return true;
        return false;
    }
}

namespace perlin::frame {
    // A non-rideable vehicle must not fall through to the generic entity rules.
    inline std::optional<bool> RideInteraction(std::string_view type) {
        if (type == "minecraft:cushion")
            return true;
        const auto name = str::StripAnyNamespace(type);
        if (name.contains("boat") || name.contains("raft"))
            return !name.contains("chest");
        if (type.contains("minecart"))
            return type == "minecraft:minecart";
        return std::nullopt;
    }

    inline bool TakesItemUse(std::string_view type) {
        if (const auto allowed = RideInteraction(type))
            return *allowed;
        return type == "minecraft:horse" || type == "minecraft:donkey" || type == "minecraft:mule" ||
               type == "minecraft:camel" || type == "minecraft:strider" || type == "minecraft:pig" ||
               type == "minecraft:skeleton_horse" || type == "minecraft:zombie_horse";
    }

    inline bool InteractionTakesUse(std::string_view type, bool food) {
        if (TakesItemUse(type))
            return true;
        static constexpr std::string_view kUseTargets[] = {"minecraft:villager", "minecraft:villager_v2",
                                                           "minecraft:wandering_trader", "minecraft:npc",
                                                           "minecraft:armor_stand"};
        for (std::string_view target : kUseTargets)
            if (type == target)
                return true;
        return food && type.starts_with("minecraft:");
    }

    inline bool IsInteractable(std::string_view type) {
        if (const auto allowed = RideInteraction(type))
            return *allowed;
        static constexpr std::string_view kInert[] = {"minecraft:item",
                                                      "minecraft:xp_orb",
                                                      "minecraft:arrow",
                                                      "minecraft:snowball",
                                                      "minecraft:egg",
                                                      "minecraft:ender_pearl",
                                                      "minecraft:fireball",
                                                      "minecraft:small_fireball",
                                                      "minecraft:thrown_trident",
                                                      "minecraft:splash_potion",
                                                      "minecraft:lingering_potion",
                                                      "minecraft:xp_bottle",
                                                      "minecraft:fishing_hook",
                                                      "minecraft:lightning_bolt",
                                                      "minecraft:area_effect_cloud",
                                                      "minecraft:falling_block",
                                                      "minecraft:tnt"};
        for (std::string_view inert : kInert)
            if (type == inert)
                return false;
        return !type.empty() && type != "minecraft:player";
    }
}
