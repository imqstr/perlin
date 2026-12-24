#pragma once
#include "util/Ecs.hpp"

#include <span>

namespace perlin::entity {
    std::span<const ecs::System> bedrockActorSystems();
}
