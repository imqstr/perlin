#pragma once
#include "client/systems/player/system/shared/MovementSystems.hpp"
#include "network/java/JavaVersions.hpp"

namespace perlin::movement {
    const MovementSystems& javaMovement(java::Version version);
}
