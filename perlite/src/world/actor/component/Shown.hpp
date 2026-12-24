#pragma once
#include "world/actor/view/ActorLook.hpp"

#include <cstdint>

namespace perlin::server::actor {
    struct Shown {
        float x = 0, y = 0, z = 0;
        uint8_t yaw = 0, headYaw = 0;
        ActorLook look;
        int16_t held = 0;
    };
}
