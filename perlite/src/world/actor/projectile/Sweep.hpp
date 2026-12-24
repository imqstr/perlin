#pragma once
#include "world/actor/access/Level.hpp"
#include "world/actor/component/Position.hpp"
#include "world/actor/component/Velocity.hpp"

#include <optional>

namespace perlin::server::actor {
    // Where the way from a point first enters a box, as a fraction of the way; nothing when it misses.
    std::optional<double> enterBox(const Position& from, const Velocity& way, const Position& lowest,
                                   const Position& highest);
    // Where the way first meets a full block.
    std::optional<double> enterBlock(const Level& level, const Position& from, const Velocity& way);
}
