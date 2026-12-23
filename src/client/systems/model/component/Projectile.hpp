#pragma once
#include "client/systems/model/ProjectileMotion.hpp"

#include <cstdint>

namespace perlin::entity {
    struct Projectile {
        motion::ProjectileProfile profile;
        bool arrow = false, sticks = false;
        bool heardFromServer = false, motionFresh = false;
        glm::dvec3 correction{0.0}, lastServer{0.0};
        int ticksSinceServer = 0, motionAge = 0;
        uint32_t waterTicks = 0;
    };
}
