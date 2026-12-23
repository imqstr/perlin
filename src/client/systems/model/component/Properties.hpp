#pragma once
#include "client/systems/model/SnapshotProperties.hpp"

namespace perlin::entity {
    struct Properties {
        SnapshotProperties<float> props;
        SnapshotProperties<std::string> propText;
    };
}
