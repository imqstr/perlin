#pragma once
#include "world/actor/system/System.hpp"

namespace perlin::server::actor {
    inline void indexActors(SharedWrite<Grid> grid, SharedWrite<Budget> budget, Everyone everyone) {
        *budget = {};
        everyone.index(*grid);
    }
}
