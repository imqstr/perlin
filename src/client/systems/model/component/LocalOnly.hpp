#pragma once
#include "client/systems/model/SnapshotProperties.hpp"

namespace perlin::entity {
    // An actor of a mod or a replay. The server does not know it.
    struct LocalOnly {
        SnapshotProperties<float> molangVariables;
    };
}
