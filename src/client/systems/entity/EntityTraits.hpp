#pragma once
#include "client/systems/actor/ProjectileMotion.hpp"

#include <string_view>

namespace perlin::entity {
    // What an entity type is, resolved once when its actor appears.
    struct EntityTraits {
        bool projectile = false;
        bool paddles = false;
        float bedrockDeathFall = 90.0f; // degrees
    };

    inline EntityTraits TraitsOf(std::string_view type) {
        return {.projectile = motion::Profile(type).has_value(),
                .paddles = type == "minecraft:boat" || type == "minecraft:chest_boat",
                .bedrockDeathFall = type.ends_with(":ender_dragon") || type.ends_with(":wither") ? 0.0f
                                    : type.ends_with(":spider")                                  ? 180.0f
                                                                                                 : 90.0f};
    }
}
