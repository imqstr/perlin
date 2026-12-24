#include "world/actor/misc/SmallBodyMotion.hpp"

#include "world/actor/access/Level.hpp"
#include "world/actor/component/Position.hpp"
#include "world/actor/component/Velocity.hpp"

#include <cmath>

namespace perlin::server::actor {
    bool moveSmallBody(const Level& level, Position& position, Velocity& velocity, double sideHeight) {
        double x = position.x + velocity.x, y = position.y + velocity.y, z = position.z + velocity.z;
        bool landed = false;
        if (level.solidBlock(position.x, y, position.z)) {
            landed = velocity.y < 0;
            y = landed ? std::floor(y) + 1.0 : position.y;
            velocity.y = 0;
        }
        if (level.solidBlock(x, y + sideHeight, position.z)) {
            x = position.x;
            velocity.x = 0;
        }
        if (level.solidBlock(x, y + sideHeight, z)) {
            z = position.z;
            velocity.z = 0;
        }
        position = {x, y, z};
        return landed;
    }
}
