#pragma once
#include "world/actor/spawn/NaturalSpawner.hpp"
#include "world/actor/system/System.hpp"

namespace perlin::server::actor {
    inline void indexActors(SharedWrite<Grid> grid, SharedWrite<Budget> budget, Everyone everyone) {
        *budget = {};
        everyone.index(*grid);
    }

    inline void spawnMobs(SharedWrite<SpawnClock> clock, NaturalSpawner spawner) {
        if (++clock->ticks % 20 == 0) {
            spawner.spawnAroundPlayers();
        }
    }
}
