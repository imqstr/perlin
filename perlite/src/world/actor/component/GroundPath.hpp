#pragma once
#include "world/actor/ai/GroundNavigation.hpp"

#include <cstddef>
#include <vector>

namespace perlin::server::actor {
    struct GroundPath {
        std::vector<navigation::Node> nodes;
        size_t next = 0;
        navigation::Node goal{};
    };
}
