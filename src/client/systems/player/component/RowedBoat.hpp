#pragma once
#include "world/movement/java/1.12.2/Boat.hpp"
#include "world/movement/java/1.20.1/Physics.hpp"

#include <cstdint>

namespace perlin::movement {
    struct RowedBoat1122 {
        uint64_t runtime = 0, spawn = 0;
        uint32_t corrections = 0;
        physics::java1122::BoatState boat;
    };

    struct RowedBoat1201 {
        uint64_t runtime = 0, spawn = 0;
        physics::java1201::BoatMotion motion;
    };
}
