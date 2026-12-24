#pragma once
#include <entt/entity/fwd.hpp>

namespace perlin::server::player {
    struct Actions;
    struct World;

    // Gives the systems their surroundings. They live as long as the registry.
    void prepare(entt::registry& players, const World& world, const Actions& actions);
    void tick(entt::registry& players);
}
