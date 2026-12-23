#include "world/level/block/BlockDefinition.hpp"

#include <algorithm>
#include <iostream>
#include <string>
#include <string_view>

using namespace perlin::blocks;

static int failures = 0;

static void check(bool ok, std::string_view what) {
    if (!ok) {
        ++failures;
        std::cerr << "FAIL: " << what << '\n';
    }
}

int main() {
    for (const auto& [name, block] : kBlocks) {
        check(&find(name) == &block && &find("minecraft:" + std::string(name)) == &block,
              std::string(name) + " is found with and without its namespace");
    }
    check(find("water").replaceable && !find("stone").replaceable, "water gives way to a block");
    check(find("oak_door").interactive && find("trapdoor").interactive && find("oak_trapdoor").interactive &&
              !find("iron_door").interactive && !find("iron_trapdoor").interactive,
          "doors open by hand unless they are iron");
    check(find("iron_door").needsSupportBelow && find("iron_door").breaksWholeStack &&
              !find("trapdoor").needsSupportBelow,
          "a door stands on the block below");
    check(find("waxed_exposed_copper_chest").interactive && find("example:chest").interactive &&
              find("example:oak_door").interactive && !find("example:furnace").interactive,
          "a server block belongs to a family by its ending");
    check(find("black_candle_cake").needsSupportBelow && !find("candle_cake").needsSupportBelow,
          "the longest ending wins");
    check(find("soul_torch").ambient == AmbientParticles::SoulTorch &&
              find("stone").ambient == AmbientParticles::None,
          "a torch emits particles");
    if (failures == 0) {
        std::cout << "block definitions ok\n";
    }
    return failures != 0;
}
