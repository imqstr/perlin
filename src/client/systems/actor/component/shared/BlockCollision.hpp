#pragma once
#include "client/systems/actor/ProjectileMotion.hpp"

#include <functional>

namespace perlin::entity {
    struct BlockCollision {
        std::function<bool(double x0, double y0, double z0, double x1, double y1, double z1)> hits;
        motion::Terrain terrain;
    };
}
