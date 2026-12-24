#include "world/actor/mob/MobRegistry.hpp"

namespace perlin::server::mobs {
    void RegisterDrowned(MobRegistry& registry) {
        MobDef def{};
        def.id = "minecraft:drowned";
        def.width = 0.6f;
        def.height = 1.9f;
        def.health = 20.0f;
        def.speed = 0.23f;
        def.damage = 3.0f;
        def.flags =
            mobflag::Hostile | mobflag::Aquatic | mobflag::Burns | mobflag::Ranged | mobflag::BabyLoot;
        def.tempt = "";
        def.drops = "rotten_flesh:0:2:1;copper_ingot:1:1:0.11";
        def.families = "drowned,baby_undead,zombie,undead,monster,mob";
        def.held = "minecraft:trident";
        def.heldOdds = 16;
        registry.Add(def, MobCategory::Hostile);
    }
}
