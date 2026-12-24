#include "world/actor/mob/MobRegistry.hpp"

namespace perlin::server::mobs {
    void RegisterFish(MobRegistry& registry) {
        const auto add = [&](const char* id, float width, float height, float speed, const char* drops) {
            MobDef d{};
            d.id = id;
            d.width = width;
            d.height = height;
            d.health = 3;
            d.speed = speed;
            d.flags = mobflag::Aquatic;
            d.drops = drops;
            d.families = "aquatic,fish,mob";
            registry.Add(d, MobCategory::Passive);
        };
        add("minecraft:cod", .5f, .3f, .15f, "cod:1:1:1");
        add("minecraft:salmon", .7f, .4f, .16f, "salmon:1:1:1");
        add("minecraft:tropicalfish", .5f, .4f, .15f, "tropical_fish:1:1:1");
        add("minecraft:pufferfish", .35f, .35f, .12f, "pufferfish:1:1:1");
    }
}
