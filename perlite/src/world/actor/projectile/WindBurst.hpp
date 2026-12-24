#pragma once
#include "world/actor/access/Level.hpp"
#include "world/actor/component/Landed.hpp"
#include "world/actor/component/Position.hpp"

namespace perlin::server::actor {
    // Throws the players around a wind charge that burst.
    void pushPlayers(const Level& level, const Landed& at, const Position& origin, float height,
                     uint64_t shooter);
}
