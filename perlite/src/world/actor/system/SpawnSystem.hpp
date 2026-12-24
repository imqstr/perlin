#pragma once
#include "world/actor/system/System.hpp"
#include "world/actor/spawn/NaturalSpawner.hpp"

namespace perlin::server::actor {
    inline void spawnMobs(SharedWrite<SpawnClock> clock, NaturalSpawner spawner) {
        if (++clock->ticks % 20 == 0) {
            spawner.spawnAroundPlayers();
        }
    }
}
