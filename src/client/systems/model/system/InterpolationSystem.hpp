#pragma once
#include "client/systems/model/component/Interpolation.hpp"

#include <entt/entity/registry.hpp>

namespace perlin::entity {
    void interpolate(entt::registry& world);
    void interpolateTo(entt::registry& world, entt::entity actor, const Interpolation::Target& target);
}
