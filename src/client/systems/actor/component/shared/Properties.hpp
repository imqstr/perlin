#pragma once
#include "client/systems/actor/SnapshotProperties.hpp"

namespace perlin::entity {
    struct Properties {
        SnapshotProperties<float> props;
        SnapshotProperties<std::string> propText;
    };
}
