#include "client/systems/model/OffhandParity.hpp"
#include "client/systems/player/OffhandRules.hpp"
#include <cstdio>

using namespace perlin;
static int checks = 0, failures = 0;
#define CHECK(...)                                                                                           \
    do {                                                                                                     \
        ++checks;                                                                                            \
        if (!(__VA_ARGS__)) {                                                                                \
            ++failures;                                                                                      \
            std::printf("FAIL line %d\n", __LINE__);                                                         \
        }                                                                                                    \
    } while (0)
int main() {
    for (auto name :
         {"offhand", "off_hand", "Off-hand Parity", "offhand_parity", "offhand_parity_experiment"})
        CHECK(offhand::IsParityExperiment(name));
    for (auto name : {"", "upcoming_creator_features", "nether_spawning_rebalancing", "offhand_disabled"})
        CHECK(!offhand::IsParityExperiment(name));
    for (auto name : {"minecraft:stone", "minecraft:diamond_sword", "minecraft:apple", "custom:thing"}) {
        CHECK(offhand::Allowed(name, true));
        CHECK(!offhand::Allowed(name, false));
    }
    for (auto name : {"minecraft:shield", "minecraft:arrow", "minecraft:totem_of_undying"}) {
        CHECK(offhand::Allowed(name, true));
        CHECK(offhand::Allowed(name, false));
    }
    CHECK(!offhand::Allowed("", true));
    for (bool sneaking : {false, true})
        for (bool equipped : {false, true})
            for (bool active : {false, true}) {
                CHECK(offhand::ShieldBlocking(true, sneaking, equipped, active) == (equipped && active));
                CHECK(offhand::ShieldBlocking(false, sneaking, equipped, active) == (equipped && sneaking));
            }
    ui::HudItem empty, shield, sword, axe, apple, block;
    shield.name = "minecraft:shield";
    shield.count = 1;
    sword.name = "minecraft:diamond_sword";
    sword.count = 1;
    axe.name = "minecraft:diamond_axe";
    axe.count = 1;
    apple.name = "minecraft:apple";
    apple.count = 1;
    block.name = "minecraft:stone";
    block.count = 64;
    block.blockRuntimeId = 1;
    CHECK(offhand::UseOffhand(empty, shield, true));
    CHECK(!offhand::UseOffhand(empty, shield, false));
    CHECK(offhand::UseOffhand(sword, shield, true));
    CHECK(offhand::UseOffhand(axe, shield, true, "minecraft:stone"));
    CHECK(!offhand::UseOffhand(axe, shield, true, "minecraft:oak_log"));
    CHECK(!offhand::UseOffhand(apple, shield, true));
    CHECK(!offhand::UseOffhand(block, shield, true));
    CHECK(offhand::UseOffhand(sword, block, true));
    std::printf("offhand parity: %d checks, %d failures\n", checks, failures);
    return failures != 0;
}
