#pragma once
#include "world/actor/boss/DragonPhase.hpp"

namespace perlin::server::actor {
    struct Dragon {
        DragonPhase phase = DragonPhase::Holding;
        int ticks = 0;
        int flames = 0;
        int flinchTicks = 0;
        float damageWhileSitting = 0;
        int node = -1; // on the ring it circles
        bool clockwise = false;
        double goalX = 0, goalY = 0, goalZ = 0;
    };
}
