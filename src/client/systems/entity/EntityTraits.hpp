#pragma once
#include "client/systems/actor/ProjectileMotion.hpp"

#include <string_view>

namespace perlin::entity {
    // What an entity type is, resolved once when its actor appears.
    struct EntityTraits {
        bool projectile = false;
        bool paddles = false;
    };

    inline EntityTraits TraitsOf(std::string_view type) {
        return {.projectile = motion::Profile(type).has_value(),
                .paddles = type == "minecraft:boat" || type == "minecraft:chest_boat"};
    }
}
