#pragma once
#include "world/actor/boss/DragonPhase.hpp"

namespace perlin::server::actor {
    struct Dragon {
        DragonPhase phase = DragonPhase::Holding;
        int ticks = 0;
        int flames = 0;
        int flinchTicks = 0;
        float damageWhileSitting = 0;
        double goalX = 0, goalY = 0, goalZ = 0;
    };
}
