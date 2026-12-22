#include "client/systems/player/InteractionRules.hpp"

#include <iostream>
#include <string>
#include <string_view>
#include <vector>

static int CheckDestroyableBlocks() {
    using perlin::interaction::ListsDestroyableBlock;
    const std::vector<std::string> entries{"minecraft:stone", "dirt", "custom:glass"};
    for (std::string_view block : {"stone", "minecraft:stone", "dirt", "minecraft:dirt", "custom:glass"}) {
        if (!ListsDestroyableBlock(entries, block)) {
            std::cerr << "Missing CanDestroy match for " << block << '\n';
            return 1;
        }
    }

    for (std::string_view block :
         {"glass", "minecraft:glass", "custom:stone", "Stone", "minecraft:minecraft:stone", ""}) {
        if (ListsDestroyableBlock(entries, block)) {
            std::cerr << "Unexpected CanDestroy match for " << block << '\n';
            return 1;
        }
    }

    if (ListsDestroyableBlock({}, "stone")) {
        std::cerr << "An empty CanDestroy list matched a block\n";
        return 1;
    }
    return 0;
}

int main() {
    using perlin::interaction::RepeatsAirUse;
    static_assert(RepeatsAirUse("minecraft:ender_pearl"));
    static_assert(RepeatsAirUse("minecraft:wind_charge"));
    for (const auto name : {"minecraft:snowball", "minecraft:egg", "minecraft:blue_egg",
                            "minecraft:brown_egg", "minecraft:ender_eye", "minecraft:experience_bottle",
                            "minecraft:splash_potion", "minecraft:lingering_potion", "minecraft:trident"}) {
        if (!RepeatsAirUse(name)) {
            std::cerr << "Missing repeated air use for " << name << '\n';
            return 1;
        }
    }
    static_assert(!RepeatsAirUse("minecraft:crossbow"));
    static_assert(!RepeatsAirUse("custom:wind_charge"));
    static_assert(!RepeatsAirUse(""));

    if (CheckDestroyableBlocks())
        return 1;

    struct EntityCase {
        std::string_view type;
        bool interactable;
        bool takesUse;
        bool takesFoodUse;
    };
    constexpr EntityCase cases[] = {
        {"minecraft:cushion", true, true, true},
        {"custom:oak_boat", true, true, true},
        {"custom:chest_raft", false, false, false},
        {"minecraft:chest_boat", false, false, true},
        {"minecraft:minecart", true, true, true},
        {"minecraft:chest_minecart", false, false, true},
        {"custom:minecart", false, false, false},
        {"minecraft:villager", true, true, true},
        {"minecraft:horse", true, true, true},
        {"minecraft:cow", true, false, true},
        {"minecraft:arrow", false, false, true},
        {"minecraft:player", false, false, true},
        {"", false, false, false},
    };

    // Food use is queried separately from whether the entity can be targeted.
    for (const auto& test : cases) {
        if (perlin::frame::IsInteractable(test.type) != test.interactable ||
            perlin::frame::InteractionTakesUse(test.type, false) != test.takesUse ||
            perlin::frame::InteractionTakesUse(test.type, true) != test.takesFoodUse) {
            std::cerr << "Unexpected interaction rules for " << test.type << '\n';
            return 1;
        }
    }
}
