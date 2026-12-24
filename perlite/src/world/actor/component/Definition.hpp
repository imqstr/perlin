#pragma once
#include "world/actor/mob/MobDef.hpp"

namespace perlin::server::actor {
    struct Definition {
        const MobDef* def = nullptr;
    };
}
