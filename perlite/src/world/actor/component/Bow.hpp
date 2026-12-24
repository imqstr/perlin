#pragma once
#include "world/actor/mob/VanillaEntities.hpp"

namespace perlin::server::actor {
    struct Bow {
        VanillaRangedAttack normal, hard;
        int cooldown = 0;
        bool seesTarget = false;
    };
}
