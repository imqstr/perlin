#pragma once
#include <cstdint>

namespace perlin::entity {
    // Only actors of a Java session have it.
    struct JavaMotion {
        uint32_t javaVehicleCorrectionSerial = 0;
        uint32_t javaMotionSerial = 0;
        double javaKnockbackResistance = 0;
    };
}
