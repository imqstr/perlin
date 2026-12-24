#pragma once
#include <entt/entity/registry.hpp>

namespace perlin::entity {
    // The poses that the game keeps for its animals and vehicles, once a tick.
    void poseAnimals(entt::registry& world);
}
