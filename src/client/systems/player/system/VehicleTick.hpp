#pragma once
#include "util/Ecs.hpp"

#include <span>

namespace perlin::movement {
    extern const std::span<const ecs::System> vehicleTick;
    extern const std::span<const ecs::System> vehicleCorrection;
}
