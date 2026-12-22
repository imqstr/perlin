#include "client/systems/player/InteractionRules.hpp"

#include <iostream>
#include <string>
#include <string_view>
#include <vector>

int main() {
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
}
