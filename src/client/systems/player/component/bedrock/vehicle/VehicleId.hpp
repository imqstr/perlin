#pragma once
#include <cstdint>

namespace perlin::movement::vehicle {
    struct VehicleId {
        int64_t uniqueId = 0;
        uint64_t runtimeId = 0;
    };
}
