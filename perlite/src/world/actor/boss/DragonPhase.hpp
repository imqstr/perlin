#pragma once
#include <cstdint>

namespace perlin::server::actor {
    enum class DragonPhase : uint8_t {
        Holding,
        Strafing,
        Approaching,
        Landing,
        Scanning,
        Roaring,
        Flaming,
        TakingOff,
        Charging
    };
}
