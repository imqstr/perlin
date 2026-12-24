#include "world/actor/mob/VanillaEntities.hpp"
#include <iostream>
int main(int argc, char** argv) {
    using namespace perlin::server;
    VanillaEntity e;
    if (!VanillaEntities::ParseEntity(
            R"({"minecraft:entity":{"description":{"identifier":"test:mob"},"components":{"minecraft:behavior.nearest_attackable_target":{"must_see":true,"must_see_forget_duration":17,"entity_types":[{"filters":{"any_of":[{"test":"is_family","subject":"other","value":"player"},{"test":"is_family","subject":"other","value":"villager"}]},"max_dist":35}]},"minecraft:behavior.ranged_attack":{"attack_range":{"min":0,"max":15},"attack_interval":{"min":2,"max":3}},"minecraft:behavior.random_stroll":{"speed_multiplier":0.8,"interval":100}}}})",
            e))
        return 1;
    if (e.brain.playerRange != 35 || e.brain.forgetTicks != 340 || !e.brain.mustSee ||
        e.brain.ranged.radius != 15 || e.brain.ranged.minTicks != 40 || e.brain.ranged.maxTicks != 60 ||
        e.brain.strollInterval != 100)
        return 2;
    if (argc == 2) {
        auto& v = VanillaEntities::Instance();
        auto n = v.Load(argv[1]);
        const auto* creeper = v.Get("minecraft:creeper");
        if (!creeper || creeper->brain.swellStart != 2.5f || creeper->brain.swellStop != 6 ||
            creeper->brain.fuseTicks != 30 || creeper->brain.meleeReach != 0 ||
            creeper->brain.meleeSpeed != 1.25f)
            return 4;
        const auto* zombie = v.Get("minecraft:zombie");
        const auto* skeleton = v.Get("minecraft:skeleton");
        const auto* bogged = v.Get("minecraft:bogged");
        if (!zombie || !skeleton || !bogged || zombie->brain.playerRange != 35 ||
            zombie->brain.forgetTicks != 340 || skeleton->brain.ranged.minTicks != 60 ||
            skeleton->brain.hardRanged.minTicks != 40 || bogged->brain.ranged.minTicks != 70 ||
            bogged->brain.hardRanged.minTicks != 50)
            return 3;
        std::cout
            << n
            << " entity documents; zombie 35 blocks/340 ticks, skeleton normal/hard 60/40 ticks, bogged 70/50 ticks\n";
    }
    std::cout << "Mob brain parameter tests passed\n";
}
