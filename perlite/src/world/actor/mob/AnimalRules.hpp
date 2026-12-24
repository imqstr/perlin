#pragma once
#include "world/actor/mob/MobDef.hpp"
#include "world/actor/mob/VanillaEntities.hpp"

namespace perlin::server::actor {
    // What a breedable mob eats, how it is tamed and how it grows up; null for the others.
    const VanillaAnimal* animalRules(const MobDef& def);
}
