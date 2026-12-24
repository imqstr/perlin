#pragma once
#include "world/actor/component/Position.hpp"
#include "world/actor/component/Rotation.hpp"

#include <cmath>
#include <numbers>

namespace perlin::server::actor {
    struct DragonHead {
        double x = 0, z = 0;
        double forwardX = 0, forwardZ = 0;
    };

    // The dragon's head is 6.5 blocks in front of its middle.
    inline DragonHead dragonHead(const Position& position, const Rotation& rotation) {
        const double yaw = rotation.yaw * std::numbers::pi / 180.0;
        const double x = -std::sin(yaw), z = std::cos(yaw);
        return {position.x + x * 6.5, position.z + z * 6.5, x, z};
    }
}
