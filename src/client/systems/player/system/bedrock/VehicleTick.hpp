#pragma once
#include "util/Ecs.hpp"

#include <entt/entity/registry.hpp>

namespace perlin::movement::vehicle {
    // One tick of the driven vehicle, live and when it is replayed after a correction.
    void tickVehicles(entt::registry& vehicles);
}
