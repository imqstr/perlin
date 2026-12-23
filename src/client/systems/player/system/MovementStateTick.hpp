#pragma once
#include <entt/entity/fwd.hpp>

namespace perlin::movement {
    void tickMovementStates(entt::registry& actors);
    void tickJavaMovementStates(entt::registry& actors);
    void updateFlightPermission(entt::registry& actors);
}
