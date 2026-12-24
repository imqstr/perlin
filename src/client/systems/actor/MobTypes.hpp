#pragma once
#include "client/systems/actor/EntityTracker.hpp"
#include "client/systems/actor/ProjectileMotion.hpp"

#include <algorithm>
#include <string_view>

namespace perlin::entity {
    // The mobs whose body turns on its own. Types that servers add belong to them.
    inline bool TurnsItsBody(std::string_view type) {
        static constexpr std::string_view others[] = {
            "minecraft:agent",
            "minecraft:area_effect_cloud",
            "minecraft:balloon",
            "minecraft:boat",
            "minecraft:chalkboard",
            "minecraft:chest_boat",
            "minecraft:cushion",
            "minecraft:egg",
            "minecraft:ender_crystal",
            "minecraft:ender_dragon",
            "minecraft:evocation_fang",
            "minecraft:eye_of_ender_signal",
            "minecraft:falling_block",
            "minecraft:fireworks_rocket",
            "minecraft:fishing_hook",
            "minecraft:glow_item_frame",
            "minecraft:ice_bomb",
            "minecraft:item",
            "minecraft:item_frame",
            "minecraft:leash_knot",
            "minecraft:lightning_bolt",
            "minecraft:moving_block",
            "minecraft:ominous_item_spawner",
            "minecraft:painting",
            "minecraft:player",
            "minecraft:shulker",
            "minecraft:tnt",
            "minecraft:xp_orb",
        };
        return !type.ends_with("minecart") && !std::ranges::contains(others, type) && !motion::Profile(type);
    }

    // The flag that makes a mob move its legs faster.
    inline uint64_t HurriesWhile(std::string_view type) {
        return type.ends_with(":blaze") ? flag::Charged : flag::Onfire;
    }
}
