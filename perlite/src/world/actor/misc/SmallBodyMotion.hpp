#pragma once
#include "world/actor/access/Level.hpp"
#include "world/actor/component/Position.hpp"
#include "world/actor/component/Velocity.hpp"

namespace perlin::server::actor {
    // Moves something that collides like a point, one axis after the other. Returns whether it landed.
    bool moveSmallBody(const Level& level, Position& position, Velocity& velocity, double sideHeight);
}
