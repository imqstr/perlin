#pragma once
#include "world/movement/PlayerPhysics.hpp"

namespace perlin::movement {
    struct ClimbAbility {
        bool ladders = true, walls = false, powderSnow = false;

        bool climbs(const physics::BlockShape& block) const {
            return walls || (ladders && (block.climbable || (block.powderSnow && powderSnow)));
        }
    };
}
