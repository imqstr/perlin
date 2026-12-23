#pragma once
#include "client/systems/player/system/MovementStateTick.hpp"
#include "network/java/JavaVersions.hpp"

namespace perlin::movement {
    const MovementSystems& javaMovement(java::Version version);
}
