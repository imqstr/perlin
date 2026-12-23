#pragma once
#include <optional>
#include <string_view>

namespace perlin::physics::java189 {
    // How far the target box of an entity grows. Nothing for entities that the crosshair ignores.
    inline std::optional<double> PickRadius(std::string_view type) {
        if (type == "minecraft:arrow" || type == "minecraft:snowball" || type == "minecraft:egg" ||
            type == "minecraft:small_fireball" || type == "minecraft:ender_pearl" ||
            type == "minecraft:wither_skull" || type == "minecraft:eye_of_ender_signal" ||
            type == "minecraft:splash_potion" || type == "minecraft:xp_bottle" ||
            type == "minecraft:fireworks_rocket" || type == "minecraft:fishing_hook" ||
            type == "minecraft:xp_orb" || type == "minecraft:item")
            return std::nullopt;
        return type == "minecraft:fireball" ? 1.0 : double(.1f);
    }
    // The targets that an attack affects on the client, including deflected fireballs.
    inline bool AttackKnocksBack(std::string_view type, bool player) {
        return player || type == "minecraft:minecart" || type == "minecraft:boat" ||
               type == "minecraft:ender_crystal" || type == "minecraft:fireball";
    }
}
