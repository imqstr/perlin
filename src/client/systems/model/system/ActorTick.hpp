#pragma once
#include "network/java/JavaVersions.hpp"
#include "util/Ecs.hpp"

#include <span>

namespace perlin::entity {
    std::span<const ecs::System> bedrockActorSystems();
    std::span<const ecs::System> javaActorSystems(java::Version version);
}
