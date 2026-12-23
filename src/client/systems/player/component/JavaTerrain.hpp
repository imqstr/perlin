#pragma once
#include "world/movement/java/1.8.9/Physics.hpp"

#include <vector>

namespace perlin::movement {
    struct JavaTerrain {
        const physics::World* blocks;
        java::BorderBounds border;
        std::vector<physics::Box> obstacles;
        int bottomY = 0;
        bool ultraWarm = false;

        physics::java189::BorderedWorld around(physics::State& body) const {
            return {*blocks, border, body, obstacles};
        }
    };
}
