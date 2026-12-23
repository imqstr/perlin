#pragma once
#include "util/Ecs.hpp"

#include <span>

namespace perlin::movement::vehicle {
    // One tick of the driven vehicle, live and when it is replayed after a correction.
    extern const std::span<const ecs::System> vehicleTick;
}
